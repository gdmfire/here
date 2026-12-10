# Run inside the course BusyBox guest.
if ! test -d /sys/class/misc; then mount -t sysfs sysfs /sys; fi
if ! test -r /proc/interrupts; then mount -t proc proc /proc; fi
if ! test -c /dev/hwrng; then
    IFS=: read -r major minor </sys/class/misc/hw_random/dev &&
    mknod /dev/hwrng c "$major" "$minor"
fi
ls -l /dev/hwrng
cat /sys/class/misc/hw_random/rng_current &&
dd if=/dev/hwrng of=/tmp/ch5-rng bs=16 count=2 &&
test "$(wc -c </tmp/ch5-rng)" -eq 32 &&
od -An -tx1 /tmp/ch5-rng &&
cat /proc/interrupts &&
echo RNG_READ_PASS
