#!/usr/bin/env bash
# Boot the QNX 8.0 QEMU image with user-mode networking (works in WSL2, where the bridge
# networking from `mkqnximage --run` leaves the guest on 169.254.x.x).
# The guest's sshd is forwarded to localhost:2222:
#   ssh -p 2222 root@localhost
#   scp -P 2222 <file> root@localhost:/tmp/
# Command from Chris's Window 1 report (Dec 11), where it worked in WSL2.
# Usage: scripts/run-qemu-usernet.sh        (VM directory: $QNX_VM_DIR, default ~/qnxvm)
# Quit QEMU with Ctrl-A then X.
set -eu
cd "${QNX_VM_DIR:-$HOME/qnxvm}"
exec qemu-system-x86_64 -smp 2 --enable-kvm --cpu host -m 1G \
  -drive file=output/disk-qemu.vmdk,if=ide,id=drv0 \
  -netdev user,id=net0,hostfwd=tcp::2222-:22 \
  -device virtio-net-pci,netdev=net0,mac=52:54:00:73:91:ef \
  -pidfile output/qemu.pid -nographic -kernel output/ifs.bin -serial mon:stdio \
  -object rng-random,filename=/dev/urandom,id=rng0 -device virtio-rng-pci,rng=rng0
