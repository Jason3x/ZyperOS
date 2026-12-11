#!/bin/sh
# cardslot itself, in a privileged container on Docker's own kernel: a loop
# device stands for the card in TF2. A loop device is there before its file
# is, and attaching one sends "change", not the "add" a card in a slot
# sends, so each case attaches the card first and starts cardslot after (its
# look at sysfs at its start, the same reading as an add). Real mounts, real
# fsck.fat and e2fsck, the real FIFO and state file. Run it from this folder:
#   docker run --rm --privileged -u 0 -v plastron-work:/work:ro -v $PWD/../src:/s:ro \
#     -v $PWD/live.sh:/live.sh:ro plastron-builder sh /live.sh
set -u
O=/work/release-output-r36s
cd /tmp
gcc -std=gnu11 -O2 -Wall -Wextra -o /usr/sbin/cardslot /s/cardslot.c /s/card.c || exit 1
mkdir -p /opt/bin && ln -sf $O/host/sbin/fsck.fat /opt/bin/fsck.fat
export PATH=/opt/bin:$PATH
mkdir -p /mnt/SDCARD2 /etc/default /mnt/SDCARD/logs
truncate -s 64M fat.img; $O/host/sbin/mkfs.fat -F 32 -s 1 -n GAMES fat.img >/dev/null
truncate -s 32M ext.img; mke2fs -q -t ext4 -L extgames ext.img
truncate -s 8M zero.img
D=$(losetup -f); D=${D#/dev/}
printf 'DISK=%s\nSLOT=TF2\nCHECK_LOG=/mnt/SDCARD/logs/second-card-check.txt\n' "$D" > /etc/default/cardslot
st() { sed -n 's/^state //p' /run/cardslot/state 2>/dev/null; }
waitfor() { i=0; while [ "$(st)" != "$1" ] && [ $i -lt 300 ]; do sleep 0.1; i=$((i+1)); done; echo "  state: $(st) (wanted $1, about $((i*100)) ms)"; }
start() { losetup "/dev/$D" "$1"; rm -f /run/cardslot/state; cardslot 2>>/tmp/cs.err & CS=$!; }
stop() { kill $CS; wait $CS; echo "  stopped: exit $?, mounts at SDCARD2 after: $(grep -c ' /mnt/SDCARD2 ' /proc/mounts)"; losetup -d "/dev/$D"; }
echo "== a clean FAT32 card"; start fat.img; waitfor mounted
grep " /mnt/SDCARD2 " /proc/mounts | sed 's/^/  /'
sed -n 's/^\(dev\|fs\|kind\|label\|serial\|checked\|mount_ms\) /  \1 /p' /run/cardslot/state
echo "== Eject with a file open on it"; touch /mnt/SDCARD2/x; exec 8>/mnt/SDCARD2/x
echo eject > /run/cardslot/ctl; i=0; while ! grep -q refused /run/cardslot/state && [ $i -lt 50 ]; do sleep 0.1; i=$((i+1)); done
echo "  state: $(st); $(grep refused /run/cardslot/state)"
exec 8>&-
echo "== Eject again, the file closed"; echo eject > /run/cardslot/ctl; waitfor ejected
echo "  mounts at SDCARD2: $(grep -c ' /mnt/SDCARD2 ' /proc/mounts)"
echo "== Flash Drive's hold of the ejected card, then its release"; echo hold > /run/cardslot/ctl; waitfor held
echo release > /run/cardslot/ctl; waitfor mounted
echo "== a hold while mounted"; echo hold > /run/cardslot/ctl; waitfor held
echo "  mounts at SDCARD2: $(grep -c ' /mnt/SDCARD2 ' /proc/mounts)"
echo release > /run/cardslot/ctl; waitfor mounted
echo "== stop with the card mounted"; stop
echo "== the FAT32 card not unmounted cleanly (Linux's state byte set)"; printf '\001' | dd of=fat.img bs=1 seek=65 conv=notrunc 2>/dev/null
start fat.img; waitfor mounted
sed -n 's/^\(checked\|status\|check_ms\) /  \1 /p' /run/cardslot/state
echo "  report: $(grep -- '---' /mnt/SDCARD/logs/second-card-check.txt | tail -1 | cut -c1-110)"
stop
echo "  the dirty byte after: $(od -An -tu1 -j65 -N1 fat.img)"
echo "== an ext4 card"; start ext.img; waitfor mounted
sed -n 's/^\(kind\|label\|serial\) /  \1 /p' /run/cardslot/state
grep " /mnt/SDCARD2 " /proc/mounts | sed 's/^/  /'
stop
echo "== an empty card"; start zero.img; waitfor unreadable; stop
echo "== cardslot's own lines (its stderr, where /dev/kmsg is not writable)"; sed 's/^/  /' /tmp/cs.err | head -30
