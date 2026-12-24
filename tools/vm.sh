#!/bin/sh
# Run inside the build root by tools/vm: make the disk and initramfs of a virtual iPad from
# out/elios-rootfs.tar.gz. Only the kernel, its modules and an SSH key are the VM's own.
set -e
V=/work/vm; K=$V/k; REL=$(ls $K/lib/modules); M=$K/lib/modules/$REL
[ -f $M/modules.dep ] || depmod -b $K $REL
if [ ! -d $V/trimmed ]; then  # the full kernel has drivers for every board; keep what the VM can use
    mkdir -p $V/trimmed.new/lib/modules; cp -r $M $V/trimmed.new/lib/modules/
    (cd $V/trimmed.new/lib/modules/$REL/kernel
     rm -rf sound/soc drivers/media drivers/infiniband drivers/scsi drivers/net/ethernet drivers/staging
     find drivers/gpu/drm -mindepth 1 -maxdepth 1 -type d ! -name virtio ! -name clients -exec rm -rf {} +)
    depmod -b $V/trimmed.new $REL; mv $V/trimmed.new $V/trimmed
fi
[ -f $V/key ] || ssh-keygen -q -t ed25519 -N '' -C elios-vm -f $V/key
I=$V/initramfs; rm -rf $I $V/tree; mkdir -p $I/bin $I/dev $I/proc $I/sys $I/run $I/root $I/m
tar -xzOf $V/busybox-static-*.apk bin/busybox.static > $I/bin/busybox 2>/dev/null; chmod 755 $I/bin/busybox
: > $I/m/order
for m in virtio_pci virtio_blk ext4 virtio_net nls_cp437 vfat; do
    modprobe -d $K -S $REL --show-depends $m
done | awk '$1 == "insmod" && !seen[$2]++ { print $2 }' | while read -r f; do
    n=$(basename "$f" | sed 's/\.ko.*/.ko/')
    case "$f" in *.gz) gzip -dc "$f" ;; *.zst) zstd -qdc "$f" ;; *) cat "$f" ;; esac > $I/m/$n
    echo $n >> $I/m/order
done
cat > $I/init <<'E2'
#!/bin/busybox sh
# Hands over like Orchard's initramfs: /dev, /proc, /sys and /run mounted, a network called usb0.
/bin/busybox --install -s /bin; export PATH=/bin
mount -t proc none /proc; mount -t sysfs none /sys; mount -t devtmpfs none /dev; mount -t tmpfs -o mode=755 none /run
while read -r m; do insmod /m/$m; done < /m/order
i=0; while [ ! -e /dev/vda ] && [ $i -lt 100 ]; do sleep 0.1; i=$((i+1)); done
ip link set eth0 name usb0
root=$(sed "s/.*root=\([^ ]*\).*/\1/" /proc/cmdline)
mount -t ext4 -o rw,relatime "$root" /root || exec sh
for d in dev proc sys run; do mount --move /$d /root/$d; done
exec switch_root /root /sbin/init
E2
chmod 755 $I/init
(cd $I && find . | cpio -o -H newc 2>/dev/null | gzip -1) > $V/initramfs.gz
truncate -s 0 $V/disk.img; truncate -s 2G $V/disk.img
FAKEROOTDONTTRYCHOWN=1 fakeroot sh -e -c "
    mkdir $V/tree; tar -xpzf /src/out/elios-rootfs.tar.gz -C $V/tree
    mkdir -p $V/tree/usr/lib/modules; cp -r $V/trimmed/lib/modules/$REL $V/tree/usr/lib/modules/
    echo 'permit nopass tablet as root cmd /usr/bin/vm-root' > $V/tree/etc/doas.d/vm.conf
    printf '#!/bin/sh\nexec /bin/sh -c \"\$*\"\n' > $V/tree/usr/bin/vm-root; chmod 755 $V/tree/usr/bin/vm-root; chmod 640 $V/tree/etc/doas.d/vm.conf
    mkdir -m 700 $V/tree/home/tablet/.ssh; cp $V/key.pub $V/tree/home/tablet/.ssh/authorized_keys
    chown -R 1000:1000 $V/tree/home/tablet/.ssh; chmod 600 $V/tree/home/tablet/.ssh/authorized_keys
    printf '/dev/vda / ext4 rw,relatime 0 1\n' > $V/tree/etc/fstab
    [ -z '$ELIOS_VM_ENV' ] || printf '%s\n' '$ELIOS_VM_ENV' > $V/tree/etc/elios/session.env
    chown -R 0:0 $V/tree/usr/lib/modules
    mke2fs -q -F -t ext4 -L elios -d $V/tree $V/disk.img"
rm -rf $V/tree
