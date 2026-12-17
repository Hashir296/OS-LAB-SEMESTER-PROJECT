# HashirOS Development Environment Setup

## Project Identity
- **Project Title:** Design, Customization and Recompilation of the Linux Kernel, an Open-Source Operating System
- **Custom OS Name:** HashirOS
- **Student Name:** M Hashir Hameed
- **Roll Number:** 242729
- **University:** Air University Islamabad
- **Instructor:** Mustabshera Fatima

## Pending Parameters (Do Not Guess)
- **Group Number (`G`):** `PENDING`
- **Instructor-Announced Kernel Version:** `PENDING`
- **Linux Kernel Download / Customization / Installation:** `NOT STARTED (PENDING USER INPUT)`

## Verified Ubuntu 22.04.5 LTS VM Configuration (VMware Workstation 17)
- **VM Path (D: Drive):** `D:\HashirOS-VM\HashirOS-Ubuntu2204\HashirOS-Ubuntu2204.vmx`
- **Virtual Disk:** `D:\HashirOS-VM\HashirOS-Ubuntu2204\HashirOS-Ubuntu2204.vmdk` (36 GB thin-provisioned; 7.5 GB used / 26 GB free inside Ubuntu)
- **Official ISO:** `D:\HashirOS-VM\iso\ubuntu-22.04.5-live-server-amd64.iso` (SHA256 verified: `9bc6028870aef3f74f4e16b900008179e78b130e6b0b9a140635434a46aa98b0`)
- **Resources:** 4 vCPUs (2 cores/socket), 4096 MB RAM, 3.8 GiB Swap
- **Network:** VMware NAT (`VMnet8`), DHCP IP `192.168.142.128`
- **OS Release:** Ubuntu 22.04.5 LTS (`jammy`)
- **Stock Kernel:** `5.15.0-208-generic` (x86_64, unmodified)
- **User / Hostname:** `hashir@hashiros-dev` (SSH key at `D:\HashirOS-VM\keys\id_ed25519_hashiros`)
- **Desktop / GUI:** XFCE4 + LightDM (`graphical.target`, `open-vm-tools-desktop`, `scrot`, `xfce4-screenshooter`)
- **Shared Folder:** `D:\OS LAB PROJECT` mounted inside Ubuntu at `/mnt/hgfs/OS_LAB_PROJECT`
- **Ubuntu Project Workspace:** `~/os-kernel-project/`

## Verified Installed Development & GUI Tools
- `gcc`: Ubuntu 11.4.0 (`build-essential`)
- `make`: GNU Make 4.3
- `bison`: 3.8.2 · `flex`: 2.6.4 · `dwarves` (`pahole`): v1.25
- `libncurses-dev`, `libssl-dev`, `libelf-dev`, `bc`, `cpio`, `rsync`, `zstd`, `kmod`, `patch`, `diffutils`
- `git`: 2.34.1 · `python3`: 3.10.12 · `python3-reportlab`: 3.6.8
- **KernelPulse GUI Dependencies:** `python3-pyqt5` (5.15.6), `python3-matplotlib` (3.5.1), `python3-psutil`
- `zip` / `unzip` / `tar` / `xz-utils` · `open-vm-tools-desktop` · `scrot` 1.7

## Installed Kernels & Recovery Safety
- **Active Booted Kernel:** `6.6.164-G242729-HashirOS` (#2 — HashirOS + KernelPulse upgrade)
- **Preserved Custom v1 Backup:** `/boot/vmlinuz-6.6.164-G242729-HashirOS.old` & `/boot/hashiros-v1-backup/`
- **Preserved Stock Ubuntu Recovery Kernel:** `/boot/vmlinuz-5.15.0-208-generic` (visible in 5-second GRUB menu)
- **VMware Baseline Snapshot:** `Clean-Ubuntu-22.04-Baseline`

## Existing VMs & Host Disk Status
- Existing Kali Linux and Metasploitable2 VMs were not modified or deleted.
- All VM and ISO files were kept on `D:\` (`C:\` free space unchanged at ~4.83 GB; `D:\` has ~35.27 GB free).
