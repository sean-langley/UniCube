import importlib.util
from pathlib import Path
root = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("planner", root / "tools/plan-ssid.py")
p = importlib.util.module_from_spec(spec)
spec.loader.exec_module(p)
live = """wireless.radio1=wifi-device
network.lan=interface
network.lan.device='br-lan'
network.lan_bridge=device
network.lan_bridge.type='bridge'
network.lan_bridge.name='br-lan'
network.wan=interface
network.wan.device='eth0.2'
"""
push = (root / "tests/single-wpa2.cfg").read_text()
lab = live + """network.test=interface
network.test.device='br-test'
network.test_bridge=device
network.test_bridge.type='bridge'
network.test_bridge.name='br-test'
"""
alias = lab + "network.alias=interface\nnetwork.alias.device='br-lan'\n"

def rejected(topology, cfg, network, reason, radio="radio1"):
    try:
        p.preview(topology, cfg, radio, network, "br-lan")
    except p.Rejected as error:
        assert reason in str(error), str(error)
    else:
        raise AssertionError(reason)

test = p.preview(lab, push, "radio1", "test", "br-lan")
assert test["operation"] == "add" and test["package"] == "wireless"
assert test["options"]["network"] == "test" and test["options"]["key"] == "[redacted]"
assert "synthetic-key" not in str(test)
rejected(live, push, "lan", "management")
rejected(live, push, "wan", "uplink")
rejected(alias, push, "alias", "management")
rejected(lab + "wireless.unicube_test=wifi-iface\n", push, "test", "already exists")
rejected(lab, push.replace("WPA-PSK", "SAE"), "test", "only WPA2")
rejected(lab, push.replace("synthetic-key-for-tests", "short"), "test", "key length")
rejected(lab, push + "vlan.1.id=70\n", "test", "exactly one")
rejected(lab, push + "aaa.1.wpa=2\n", "test", "duplicate")
rejected(lab, push, "test", "missing or disabled", "radio4")
print("Passed 10 offline planning cases")
