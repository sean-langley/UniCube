"""Exercise the production shell transaction with a simulated switch."""
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

SOURCE = Path(__file__).resolve().parents[1] / "lab" / "vlan99-trial.sh"
MOCK = r"""
sw() {
    case "$*" in
        "vlan 1 get ports") echo '0t 2 3 5';;
        "vlan 2 get ports") if [ ! -f "$LAB/wan-off" ]; then echo '0t 4'; fi;;
        "port 4 get pvid") if [ -f "$LAB/wan-off" ]; then echo 0; else echo 2; fi;;
        "port 2 get pvid"|"port 5 get pvid") echo 1;;
        "vlan 99 get vid") cat "$LAB/vid";;
        "vlan 99 get ports") cat "$LAB/ports";;
        "vlan 99 set vid "*) printf '%s\n' "$5" >"$LAB/vid";;
        "vlan 99 set ports "*) printf '%s\n' "$5" >"$LAB/ports";;
        "set apply") echo apply >>"$LAB/applies";;
        show)
            printf 'VLAN 1:\n vid: 1\n'
            if [ ! -f "$LAB/wan-off" ]; then printf 'VLAN 2:\n vid: 2\n'; fi
            if [ -f "$LAB/conflict" ]; then
                printf 'VLAN 12:\n vid: 72\n'
            fi;;
        *) return 2;;
    esac
}
flock() { :; }
uci() {
    case "$*" in
        "changes network") return 0;;
        "-q get system.poe_passthrough.value") echo 0;;
        "-q get network.wan"|"-q get network.wan6") [ ! -f "$LAB/wan-off" ];;
        *) return 1;;
    esac
}
controller_radio_matches() { [ "$2" = 0 ]; }
attest_mock() {
    [ "$(cat "$LAB/vid")" != "${FAIL_VID:-none}" ]
}
"""


def main():
    with TemporaryDirectory() as directory:
        lab = Path(directory)
        marker = lab / "marker"
        script = lab / "trial"
        source = SOURCE.read_text().replace("/tmp/sysinfo/board_name", "$LAB/board")
        source = source.replace("/sys/class/gpio/gpio515/value", "$LAB/poe")
        source = source.replace("/tmp/unicube-controller-port2-vlan99", "$LAB/marker")
        source = source.replace("/tmp/unicube-management.lock", "$LAB/lock")
        source = source.replace("state=/tmp/unicube-vlan99", "state=$LAB/state")
        source = source.replace("/usr/libexec/unicube-lab/attest-five-wlans.sh", "attest_mock")
        source = source.replace('case "${1:-trial}" in', MOCK + '\ncase "${1:-trial}" in', 1)
        script.write_text(source)
        (lab / "board").write_text("ubnt,aircube-ac\n")
        (lab / "vid").write_text("99\n")
        (lab / "ports").write_text("\n")

        def apply(vid, *, fail_vid="none", success=True):
            operation = "controller-tagged" if vid else "controller-default"
            env = dict(os.environ, LAB=directory, FAIL_VID=fail_vid)
            result = subprocess.run(["sh", script, operation, "0", "0", str(vid)], env=env)
            assert (result.returncode == 0) == success, (vid, result.returncode)

        def expect(vid, active):
            assert (lab / "vid").read_text().strip() == str(vid)
            assert (lab / "ports").read_text().strip() == ("0t 5t" if active else "")
            assert marker.exists() == active

        apply(70, fail_vid="70", success=False)
        expect(99, False)
        apply(70)
        expect(70, True)
        assert marker.read_text() == "99 70\n"
        applies = (lab / "applies").read_text()
        apply(70)
        assert (lab / "applies").read_text() == applies
        (lab / "conflict").touch()
        apply(72, success=False)
        assert (lab / "applies").read_text() == applies
        apply(71, fail_vid="71", success=False)
        expect(70, True)
        assert marker.read_text() == "99 70\n"
        apply(71)
        expect(71, True)
        apply(0, fail_vid="99", success=False)
        expect(71, True)
        apply(0)
        expect(99, False)
        apply(99)
        marker.write_text("99\n")
        apply(70)
        expect(70, True)
        apply(0)
        expect(99, False)
        (lab / "poe").write_text("0\n")
        apply(2, success=False)
        expect(99, False)
        (lab / "wan-off").touch()
        (lab / "poe").write_text("1\n")
        apply(2, success=False)
        expect(99, False)
        (lab / "poe").write_text("0\n")
        apply(2, fail_vid="2", success=False)
        expect(99, False)
        apply(2)
        expect(2, True)
        apply(0)
        expect(99, False)
        print("Port 2 VLAN transaction tests passed")


if __name__ == "__main__":
    main()
