"""Boot disposable images on Linux/WSL with pexpect installed."""
import shutil
import subprocess
import tempfile
import pexpect


def boot(image, cpus, reboot):
    q = pexpect.spawn("qemu-system-riscv64", [
        "-machine", "virt", "-bios", "none", "-kernel", "kernel/kernel",
        "-m", "128M", "-smp", str(cpus), "-nographic",
        "-global", "virtio-mmio.force-legacy=false",
        "-drive", f"file={image},if=none,format=raw,id=x0",
        "-device", "virtio-blk-device,drive=x0,bus=virtio-mmio-bus.0"],
        encoding="utf-8", timeout=90)
    try:
        q.expect_exact("$ ")
        if reboot:
            q.sendline("history 100")
            q.expect_exact("lotterytest")
            q.expect_exact("BOOT")
            q.expect_exact("$ ")
            return
        for cmd, expected in [("top 1", "WAITMAX"), ("top", "Enter to close"),
                              ("trace 32 wc README", "syscall read"),
                              ("lotterytest", "CPU SHARE"),
                              ("history 100", "EXIT"), ("sync", "sync")]:
            q.sendline(cmd)
            q.expect_exact(expected)
            if cmd == "top":
                q.sendline("")
            q.expect_exact("$ ")
    finally:
        if q.isalive():
            q.send("\x01x")
            q.expect(pexpect.EOF, timeout=10)
        q.close(force=True)


if __name__ == "__main__":
    subprocess.run(["make", "kernel/kernel", "fs.img"], check=True)
    with tempfile.TemporaryDirectory() as tmp:
        for cpus in (1, 3):
            image = shutil.copy("fs.img", tmp)
            boot(image, cpus, False)
            boot(image, cpus, True)
            print(f"{cpus} CPU monitoring and history checks passed")
