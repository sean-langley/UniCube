"""Exercise the radio helper's snapshot commit and rollback with isolated state."""

import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory


SOURCE = Path(__file__).resolve().parents[1] / "lab" / "radio5-apply.sh"
MOCK = r"""
uci() {
    case "$*" in
        'get wireless.radio0.band') echo 5g ;;
        'get wireless.radio0.htmode') echo VHT80 ;;
        'get wireless.radio0.channel') cat "$LAB/staged" ;;
        'set wireless.radio0.channel=44') echo 44 >"$LAB/staged" ;;
        'commit wireless') cp "$LAB/staged" "$LAB/wireless" ;;
        *) : ;;
    esac
}
flock() { :; }
attest_mock() { :; }
iw() {
    for frequency in 5180 5200 5220 5240; do
        printf ' * %s MHz [0]\n     Channel widths: VHT80\n' "$frequency"
    done
}
mv() {
    if [ "$FAIL_SNAPSHOT" = 1 ] && [ "$*" = "-f $LAB/snapshot.ABC123 $LAB/snapshot" ]; then
        touch "$LAB/commit-attempted"
        return 1
    fi
    command mv "$@"
}
"""
RADIO = r"""
restart() {
    if [ -r "$LAB/staged" ] && [ "$rolled_back" = 0 ]; then
        cp "$LAB/staged" "$LAB/live"
    else
        cp "$LAB/wireless" "$LAB/staged"
        cp "$LAB/wireless" "$LAB/live"
    fi
}
radio_ready() { :; }
rolled_back=0
"""


def main():
    with TemporaryDirectory() as directory:
        root = Path(directory)
        source = SOURCE.read_text()
        replacements = {
            "/tmp/sysinfo/board_name": "board",
            "/etc/unicube/wireless-cutover": "scope",
            "/etc/unicube/wlan-edit-config": "snapshot",
            "/etc/config/wireless": "wireless",
            "/tmp/unicube-radio5-failure": "failure",
            "/tmp/unicube-management.lock": "lock",
        }
        for original, name in replacements.items():
            source = source.replace(original, str(root / name))
        source = source.replace("/usr/libexec/unicube-lab/attest-five-wlans.sh", "attest_mock")
        source = source.replace("set -eu\n", "set -eu\n" + MOCK, 1)
        start = source.index("live5() {")
        end = source.index("saved5() {", start)
        source = source[:start] + 'live5() { [ "$(cat "$LAB/live")" = "$channel" ]; }\n' + source[end:]
        start = source.index("restart() {")
        end = source.index("replay_radio_locks() {", start)
        source = source[:start] + RADIO + source[end:]
        source = source.replace("rollback() {", "rollback() {\n    rolled_back=1")
        (root / "board").write_text("ubnt,aircube-ac\n")
        candidate = root / "scope/candidate/wireless"
        candidate.parent.mkdir(parents=True)
        for path in (candidate, root / "wireless", root / "staged", root / "live"):
            path.write_text("36\n")
        snapshot = root / "snapshot"
        snapshot.write_text("old\n")
        pending = root / "snapshot.ABC123"
        pending.write_text("new\n")

        def apply(fail):
            return subprocess.run(
                ["sh", "-s", "--", "apply", "44", "11naht80", "auto", "0"],
                input=source,
                text=True,
                env=dict(os.environ, LAB=directory, FAIL_SNAPSHOT=str(int(fail)),
                         UNICUBE_RADIO_SNAPSHOT=str(pending)),
            ).returncode

        assert apply(True) != 0
        assert (root / "commit-attempted").exists()
        assert snapshot.read_text() == "old\n"
        assert not (root / "failure").exists()
        for path in (candidate, root / "wireless", root / "live"):
            assert path.read_text() == "36\n", path
        assert apply(False) == 0
        assert snapshot.read_text() == "new\n"
        for path in (candidate, root / "wireless", root / "live"):
            assert path.read_text() == "44\n", path
        assert not pending.exists()
    print("Radio snapshot rollback and retry passed")


if __name__ == "__main__":
    main()
