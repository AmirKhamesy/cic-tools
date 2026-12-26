"""checks that the numbers in CicTools.xml fit together and match plugin.c: page_test.py CicTools.xml plugin.c"""
import re
import sys
import xml.etree.ElementTree as ET

app = ET.parse(sys.argv[1]).getroot().find("pluginApp")
code = open(sys.argv[2]).read()
fails = 0


def check(good, what):
    global fails
    print(("ok  " if good else "FAIL"), "page:", what)
    fails += not good


def ids(*path):
    return {int(e.get("id")) for p in path for e in app.findall(p)}


def can_be_grey():  # BMW's property 1
    return sorted(int(p.find("condition").get("conditionModel")) for p in app.iter("property") if p.get("id") == "1")


every = [int(e.get("id")) for e in app.iter() if e.get("id") and e.tag != "property"]
actions, models, pages = ids("actions/*"), ids("models/*"), ids("hmiStates/*")
rows = [e for e in app.iter() if e.tag in ("button", "radiobutton", "label", "list")]
check(len(every) == len(set(every)), "every number is used once")
check(all(int(e.get("action")) in actions for e in rows if e.get("action")), "every row has its action")
check(all(int(e.get(m)) in models for e in rows for m in ("model", "textModel") if e.get(m)), "every row has its models")
check(all(int(e.get("target")) in pages for e in app.iter("hmiAction")), "every link goes to a page")

used = {int(n) for e in re.findall(r"^enum \{(.*?)\};", code, re.M | re.S) for n in re.findall(r"= (\d+)", e)}
check(can_be_grey() == [273, 274], "copy and open graphs can be grey")
check(used == {int(e.get("id")) for e in app.iter("raAction")} | models | pages, "plugin.c knows the same numbers")
sys.exit(fails != 0)
