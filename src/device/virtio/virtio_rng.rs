use std::sync::atomic::{AtomicU8, Ordering};

use rand::{RngCore, SeedableRng};
use rand_chacha::ChaCha20Rng;

use super::{
    config::{VIRTQUEUE_MAX_SIZE, VirtIOFeatureSet, virtio_reserved_feature::VERSION_1},
    virtio_device::{VirtIODeviceEnum, VirtIODeviceTrait},
    virtio_mmio::VirtIODeviceStatus,
    virtio_queue::VirtQueue,
};

/// A VirtIO entropy device with one request queue and no configuration registers.
pub(crate) struct VirtIORng {
    queue: VirtQueue,
    ram_base: usize,
    status: u8,
    isr: AtomicU8,
    rng: ChaCha20Rng,
}

impl VirtIORng {
    pub(crate) fn new(ram_base: *mut u8) -> Result<Self, getrandom::Error> {
        let mut seed = [0; 32];
        getrandom::fill(&mut seed)?;
        Ok(Self::from_seed(ram_base, seed))
    }

    fn from_seed(ram_base: *mut u8, seed: [u8; 32]) -> Self {
        Self {
            queue: VirtQueue::new(ram_base, 0),
            ram_base: ram_base as usize,
            status: 0,
            isr: AtomicU8::new(0),
            rng: ChaCha20Rng::from_seed(seed),
        }
    }
}

impl VirtIODeviceTrait for VirtIORng {
    fn get_device_id(&self) -> u16 {
        VirtIODeviceEnum::VirtIORng as u16
    }

    fn status(&mut self) -> &mut u8 {
        &mut self.status
    }

    fn get_generation(&self) -> u32 {
        0
    }

    fn reset(&mut self) {
        self.queue.reset();
        self.status = 0;
        self.isr.store(0, Ordering::Release);
    }

    fn isr(&self) -> &AtomicU8 {
        &self.isr
    }

    fn irq_level(&mut self) -> bool {
        self.isr.load(Ordering::Acquire) != 0 && self.queue.interrupts_enabled()
    }

    fn get_host_feature(&self) -> VirtIOFeatureSet {
        VERSION_1
    }

    fn set_feature(&mut self, feature: VirtIOFeatureSet) {
        if feature != VERSION_1 {
            self.status &= !VirtIODeviceStatus::FEATURES_OK.bits();
        }
    }

    fn set_queue_num(&mut self, num: u32) {
        self.queue.set_queue_num(num);
    }

    fn queue_ready(&self) -> bool {
        self.queue.ready()
    }

    fn queue_select(&self, _idx: u32) {}

    fn get_num_of_queue(&self) -> u32 {
        1
    }

    fn set_desc(&mut self, addr: u64) {
        self.queue.set_desc(addr);
    }

    fn set_avail(&mut self, addr: u64) {
        self.queue.set_avail(addr);
    }

    fn set_used(&mut self, addr: u64) {
        self.queue.set_used(addr);
    }

    fn manage_one_request(&mut self) -> bool {
        // The driver permits short reads. Bound each synchronous completion.
        let mut entropy = [0u8; 256];
        let mut bytes = 0;
        let mut writable = true;
        let mut buffers = smallvec::SmallVec::<[(*mut u8, usize); 1]>::new();
        let Some(completion) = self.queue.take_one_request(|desc, _| {
            writable &= desc.device_writable();
            let len = (desc.len as usize).min(entropy.len() - bytes);
            if len != 0 {
                buffers.push((desc.get_request_package::<u8>(self.ram_base), len));
                bytes += len;
            }
        }) else {
            return false;
        };

        if writable {
            self.rng.fill_bytes(&mut entropy[..bytes]);
            let mut offset = 0;
            for (buffer, len) in buffers {
                // VirtQueue validated the complete guest range before yielding the descriptor.
                unsafe { std::ptr::copy_nonoverlapping(entropy.as_ptr().add(offset), buffer, len) };
                offset += len;
            }
        } else {
            bytes = 0;
        }
        completion.complete(bytes as u32);
        // Publish data and the used ring before asserting the PLIC line.
        self.isr.fetch_or(1, Ordering::Release);
        true
    }

    fn notify(&mut self, idx: u32) {
        let ready = VirtIODeviceStatus::DRIVER_OK | VirtIODeviceStatus::FEATURES_OK;
        if idx == 0 && self.status & ready.bits() == ready.bits() && self.queue.ready() {
            for _ in 0..VIRTQUEUE_MAX_SIZE {
                if !self.manage_one_request() {
                    break;
                }
            }
        }
    }

    fn read_config(&mut self, _offset: u64, _len: u32) -> u64 {
        0
    }

    fn write_config(&mut self, _offset: u64, _len: u32, _data: u64) {}
}

#[cfg(test)]
mod tests {
    use std::cell::UnsafeCell;

    use super::*;
    use crate::{
        device::{DeviceTrait, MemError, PlicDevice, virtio::virtio_mmio::VirtIOMMIO},
        ram_config::BASE_ADDR,
    };

    #[test]
    fn test_virtio_rng_mmio_queue_and_interrupt() {
        const DESC: usize = 0x100;
        const AVAIL: usize = 0x200;
        const USED: usize = 0x300;
        const DATA: usize = 0x400;
        const SECOND: usize = DATA + 48;
        #[repr(align(16))]
        struct AlignedRam([u8; 0x500]);

        let mut ram = AlignedRam([0; 0x500]);
        let rng = VirtIORng::from_seed(ram.0.as_mut_ptr(), [7; 32]);
        let mut mmio = VirtIOMMIO::new(Box::new(UnsafeCell::new(rng)));
        assert_eq!(mmio.read_u32(0x008), Ok(4));
        assert_eq!(mmio.read_u32(0x009), Err(MemError::LoadMisaligned));
        assert_eq!(mmio.write_u8(0x050, 0), Err(MemError::StoreMisaligned));
        assert_eq!(mmio.read_u32(0x100), Ok(0));

        mmio.write_u32(0x070, 3).unwrap(); // ACKNOWLEDGE | DRIVER
        mmio.write_u32(0x070, 11).unwrap(); // Missing VERSION_1
        assert_eq!(mmio.read_u32(0x070), Ok(3));
        mmio.set_guest_feature(VERSION_1);
        mmio.write_u32(0x070, 11).unwrap();

        mmio.write_u32(0x038, 2).unwrap();
        mmio.init_queue(
            BASE_ADDR + 1,
            BASE_ADDR + AVAIL as u64,
            BASE_ADDR + USED as u64,
        );
        assert_eq!(mmio.read_u32(0x044), Ok(0));
        mmio.init_queue(
            BASE_ADDR + DESC as u64,
            BASE_ADDR + AVAIL as u64,
            BASE_ADDR + USED as u64,
        );
        assert_eq!(mmio.read_u32(0x044), Ok(1));
        mmio.write_u32(0x070, 15).unwrap(); // DRIVER_OK

        // Descriptor zero is writable. Descriptor one is read-only.
        for (descriptor, data) in [(DESC, DATA), (DESC + 16, SECOND)] {
            ram.0[descriptor..descriptor + 8]
                .copy_from_slice(&(BASE_ADDR + data as u64).to_le_bytes());
            ram.0[descriptor + 8..descriptor + 12].copy_from_slice(&32u32.to_le_bytes());
        }
        ram.0[DESC + 12] = 2;
        ram.0[AVAIL + 6] = 1;
        ram.0[AVAIL + 2] = 2;
        mmio.write_u32(0x050, 1).unwrap(); // Unknown queue
        assert!(!mmio.irq_level());
        mmio.write_u32(0x050, 0).unwrap();

        let mut expected = [0; 32];
        ChaCha20Rng::from_seed([7; 32]).fill_bytes(&mut expected);
        assert_eq!(ram.0[DATA..DATA + 32], expected);
        assert_eq!(ram.0[SECOND..SECOND + 32], [0; 32]);
        assert_eq!(ram.0[USED + 2..USED + 4], 2u16.to_le_bytes());
        assert_eq!(ram.0[USED + 8..USED + 12], 32u32.to_le_bytes());
        assert_eq!(ram.0[USED + 16..USED + 20], 0u32.to_le_bytes());
        assert_eq!(mmio.read_u32(0x060), Ok(1));
        assert!(mmio.irq_level());
        mmio.write_u32(0x064, 1).unwrap();
        assert!(!mmio.irq_level());
        mmio.write_u32(0x070, 0).unwrap();
        assert_eq!(mmio.read_u32(0x044), Ok(0));
        assert_eq!(mmio.read_u32(0x070), Ok(0));
    }
}
