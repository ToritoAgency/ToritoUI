"""API comments and patching of calls and jumps, over HTTP."""
import http.client
import json
import os
import sys
import threading
import time

from login import start

server, program = sys.argv[1:3]
command = [server]
if os.environ.get("TORITO_VFS"):
    command += ["--vfs", os.environ["TORITO_VFS"]]
process, url = start(command)
events = []


def request(method, path, body=None, content="application/json"):
    connection = http.client.HTTPConnection("127.0.0.1", url.port, timeout=60)
    data = body if isinstance(body, bytes) else json.dumps(body).encode() if body is not None else b""
    connection.request(method, path, data, {"X-Torito-Token": url.fragment, "Content-Type": content})
    response = connection.getresponse()
    result = json.loads(response.read())
    connection.close()
    return response.status, result


def stream():
    connection = http.client.HTTPConnection("127.0.0.1", url.port, timeout=60)
    connection.request("GET", "/api/events", headers={"Cookie": "torito=" + url.fragment})
    response = connection.getresponse()
    try:
        while line := response.readline():
            if line.startswith(b"data: "):
                events.append(json.loads(line[6:]))
    except OSError:
        pass


def wait(state):
    for _ in range(400):
        status = request("GET", "/api/status")[1]
        if status["state"] == state:
            return
        time.sleep(0.05)
    raise AssertionError((state, status))


def wait_stop(expected):
    # A call patch pauses for an instant before resuming itself, so wait for the stop that is wanted.
    for _ in range(400):
        status, result = request("POST", "/api/debugger", {"action": "inspect"})
        if status == 200 and expected(result):
            return result
        time.sleep(0.05)
    raise AssertionError("the expected stop did not happen")


try:
    threading.Thread(target=stream, daemon=True).start()
    with open(program, "rb") as handle:
        image = handle.read()
    body = (b'--x\r\nContent-Disposition: form-data; name="binary"; filename="a.exe"\r\n\r\n'
            + image + b"\r\n--x--\r\n")
    status, listing = request("GET", "/api/folders?path=/")
    assert status == 200 and listing["path"] == "/" and "usr" in listing["folders"] and not listing["usable"], listing
    refused = body.replace(b"--x--\r\n", b'--x\r\nContent-Disposition: form-data; name="vfs"\r\n\r\n/usr\r\n--x--\r\n')
    status, result = request("POST", "/api/load", refused, "multipart/form-data; boundary=x")
    assert status == 400, result
    renamed = body.replace(b"--x--\r\n", b'--x\r\nContent-Disposition: form-data; name="folder"\r\n\r\nC:\\Users\\Public\r\n'
                           b'--x\r\nContent-Disposition: form-data; name="name"\r\n\r\nrenamed.exe\r\n--x--\r\n')
    status, loaded = request("POST", "/api/load", renamed, "multipart/form-data; boundary=x")
    assert status == 200, loaded
    wait("loaded")
    escape = renamed.replace(b"renamed.exe", b"..\\..\\out.exe")
    status, result = request("POST", "/api/load", escape, "multipart/form-data; boundary=x")
    assert status == 400, result
    status, loaded = request("POST", "/api/load", body, "multipart/form-data; boundary=x")
    assert status == 200, loaded
    wait("loaded")

    def disassemble(address):
        status, result = request("POST", "/api/debugger", {"action": "disassemble", "address": address})
        assert status == 200, result
        return result

    # Walk the code section until both the Sleep call and the GetTickCount jump are seen.
    sleep = jump = argument = string = None
    at = "+1000"
    for _ in range(1500):
        rows = disassemble(at)["instructions"]
        for index, row in enumerate(rows):
            comment = row.get("comment", "")
            if '"hello"' in comment:
                string = comment
            if row["mnemonic"] == "call" and comment.endswith("!Sleep"):
                sleep = row
                argument = next((r["comment"] for r in rows[:index] if "dwMilliseconds" in r.get("comment", "")), argument)
            if jump is None and row["mnemonic"].endswith("jmp") and comment.endswith("!GetTickCount()"):
                jump = row
        if len(rows) < 2 or (sleep and jump and argument and string):
            break
        at = rows[-1]["address"]
    assert sleep and jump, (sleep, jump)
    assert argument == "dwMilliseconds: 1000", argument
    assert sleep["params"] == ["dwMilliseconds"] and jump["patchable"]
    base = int(disassemble("entry")["base"], 16)
    offset = int(sleep["address"], 16) - base

    def sleep_at():
        return hex(int(disassemble("entry")["base"], 16) + offset)

    assert string == 'lpOutputString: "hello"', string

    status, result = request("POST", "/api/breakpoints", {"action": "add", "type": "code", "address": sleep["address"]})
    assert status == 200, result
    status, result = request("POST", "/api/run", {"seconds": 30})
    assert status == 200, result
    wait_stop(lambda r: "!Sleep" in r["instructions"][0].get("comment", ""))
    status, result = request("POST", "/api/debugger", {"action": "inspect"})
    current = result["instructions"][0]["comment"]
    assert current == "kernel32!Sleep(dwMilliseconds: 1000)", current

    for address, patch in [(jump["address"], {"return": "7b"}), (sleep["address"], {"args": [{"index": 0, "value": "5"}]})]:
        status, result = request("POST", "/api/patches", {"action": "add", "address": address, **patch})
        assert status == 200, result
    status, result = request("POST", "/api/resume", {})
    assert status == 200, result
    for _ in range(400):
        output = "".join(e["text"] for e in events if e["level"] == "Stdout")
        if "123 0" in output:
            break
        time.sleep(0.05)
    assert "123 0" in output, output
    # Held at exit, a snapshot can still be taken and restored.
    wait("finished")
    status, result = request("POST", "/api/load", body, "multipart/form-data; boundary=x")
    assert status == 200, result
    status, result = request("POST", "/api/run", {"seconds": 30, "holdAtExit": True})
    assert status == 200, result
    wait_stop(lambda r: r["ending"] == "finishing")
    status, result = request("POST", "/api/debugger", {"action": "inspect"})
    assert result["ending"] == "finishing", result["instructions"][0]
    status, result = request("POST", "/api/debugger", {"action": "capture"})
    assert status == 200, result
    snapshot = result["snapshots"][0]
    registers = request("POST", "/api/debugger", {"action": "inspect"})[1]["registers"]
    flags = "RFLAGS" if "RFLAGS" in registers else "EFLAGS"
    for bit in (0, 6, 7, 11):
        before = int(request("POST", "/api/debugger", {"action": "inspect"})[1]["registers"][flags], 16)
        status, result = request("POST", "/api/debugger", {"action": "write-register", "name": flags, "value": format(before ^ (1 << bit), "x")})
        assert status == 200, result
        after = int(request("POST", "/api/debugger", {"action": "inspect"})[1]["registers"][flags], 16)
        assert after == before ^ (1 << bit), (bit, hex(before), hex(after))
    status, result = request("POST", "/api/debugger", {"action": "restore", "id": snapshot})
    assert status == 200 and result["ending"] == "finishing", result
    for _ in range(100):
        notices = {e["level"]: e for e in events if e["level"] in ("Snapshot", "Rewind")}
        if "Rewind" in notices:
            break
        time.sleep(0.05)
    assert notices["Rewind"]["since"] == notices["Snapshot"]["id"], notices
    status, result = request("POST", "/api/resume", {})
    assert status == 200, result
    wait("finished")

    # A snapshot taken on a call still gets the patch that is current when it is restored.
    status, result = request("POST", "/api/load", body, "multipart/form-data; boundary=x")
    assert status == 200, result
    status, result = request("POST", "/api/breakpoints", {"action": "add", "type": "code", "address": sleep_at()})
    assert status == 200, result
    status, result = request("POST", "/api/run", {"seconds": 30, "holdAtExit": True})
    assert status == 200, result
    wait_stop(lambda r: "!Sleep" in r["instructions"][0].get("comment", ""))
    status, result = request("POST", "/api/debugger", {"action": "capture"})
    snapshot = result["snapshots"][-1]
    status, result = request("POST", "/api/patches", {"action": "add", "address": sleep_at(), "args": [{"index": 0, "value": "7"}]})
    assert status == 200, result
    status, result = request("POST", "/api/debugger", {"action": "restore", "id": snapshot})
    assert status == 200, result
    assert result["instructions"][0]["comment"] == "kernel32!Sleep(dwMilliseconds: 7)", result["instructions"][0]
    status, result = request("POST", "/api/resume", {})
    for _ in range(400):
        now = request("GET", "/api/status")[1]
        if now["ending"] == "finishing":
            break
        time.sleep(0.05)
    assert now["ending"] == "finishing", now
    status, result = request("POST", "/api/resume", {})
    wait("finished")

    # A jump patch changed after a snapshot takes effect on the first run after restoring it.
    status, result = request("POST", "/api/load", body, "multipart/form-data; boundary=x")
    assert status == 200, result
    status, result = request("POST", "/api/breakpoints", {"action": "add", "type": "api", "module": "kernel32", "function": "IsDebuggerPresent"})
    assert status == 200, result
    status, result = request("POST", "/api/run", {"seconds": 30, "holdAtExit": True})
    assert status == 200, result
    stopped = wait_stop(lambda r: "IsDebuggerPresent" in r["instructions"][0].get("comment", ""))
    entry = stopped["instructions"][0]
    assert entry["mnemonic"] == "jmp", entry
    def put(value):
        status, result = request("POST", "/api/patches", {"action": "add", "address": entry["address"], "return": value})
        assert status == 200, result

    put("5")
    status, result = request("POST", "/api/debugger", {"action": "capture"})
    snapshot = result["snapshots"][-1]
    for value, expected in (("5", " 5\r\n"), ("6", " 6\r\n"), ("7", " 7\r\n")):
        status, result = request("POST", "/api/debugger", {"action": "restore", "id": snapshot})
        assert status == 200, result
        put(value)
        seen = len(events)
        status, result = request("POST", "/api/resume", {})
        wait_stop(lambda r: r["ending"] == "finishing")
        for _ in range(100):
            output = "".join(e["text"] for e in events[seen:] if e["level"] == "Stdout")
            if expected in output:
                break
            time.sleep(0.05)
        assert expected in output, (value, output)

    status, result = request("POST", "/api/resume", {})
    wait("finished")

    # A crash pauses on the faulting instruction, survives a restore and ends on resume.
    crash = body.replace(b"--x--\r\n", b'--x\r\nContent-Disposition: form-data; name="args"\r\n\r\n["boom"]\r\n--x--\r\n')
    status, result = request("POST", "/api/load", crash, "multipart/form-data; boundary=x")
    assert status == 200, result
    status, result = request("POST", "/api/run", {"seconds": 30, "holdAtExit": True})
    assert status == 200, result
    wait_stop(lambda r: r["ending"] == "crashing")
    status, result = request("POST", "/api/debugger", {"action": "capture"})
    assert status == 200, result
    status, result = request("POST", "/api/debugger", {"action": "restore", "id": result["snapshots"][-1]})
    assert status == 200 and result["ending"] == "crashing", result
    status, result = request("POST", "/api/resume", {})
    assert status == 200, result
    for _ in range(400):
        state = request("GET", "/api/status")[1]["state"]
        if state in ("finished", "error"):
            break
        time.sleep(0.05)
    assert state in ("finished", "error"), state
    print("ok")
finally:
    process.kill()
    process.wait()
