"""Exercise precise sysfs module matching using a private test fixture."""
from pathlib import Path
import subprocess
import tempfile
root = Path("build/tests")
with tempfile.TemporaryDirectory(dir=root) as d:
    d = Path(d)
    net = d / "net"
    driver = net / "wlan0/device/driver"
    driver.mkdir(parents=True)
    marker = d / "marker"
    module = driver / "module"
    def check(expected):
        subprocess.run(["build/tests/casting-ui", "--test-driver-probe", str(net), str(marker), expected], check=True)
    check("absent")
    module.symlink_to("../../../../module/rtw88_8812au")
    check("absent")
    module.unlink()
    module.symlink_to("../../../../module/rtw88_8821au_mock")
    check("absent")
    module.unlink()
    module.symlink_to("../../../../module/rtw88_8821au")
    marker.touch()
    check("present")
    module.unlink()
    marker.unlink()
    module.symlink_to("../../../../module/8821au")
    check("absent")
print("Bound module detection: native 8821AU exact match; unrelated and experimental modules excluded.")
