# Run inside the course BusyBox guest.
if ! test -d /sys/class/block; then mount -t sysfs sysfs /sys; fi
if ! test -b /dev/vda; then
    IFS=: read -r major minor </sys/class/block/vda/dev &&
    mknod /dev/vda b "$major" "$minor"
fi
mkdir -p /mnt &&
mount -t ext4 -o ro /dev/vda /mnt &&
ls -l /mnt/user_app &&
/mnt/user_app &&
umount /mnt &&
echo DISK_APP_PASS
