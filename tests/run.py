import http.client
import json
import subprocess
import sys
import time
import tempfile
from pathlib import Path
import urllib.parse
from login import start

subprocess.run([sys.argv[2], sys.argv[3]], check=True)
vfs = tempfile.TemporaryDirectory(dir=Path(sys.argv[3]).parent)
p, url = start([sys.argv[1], '--vfs', vfs.name], stderr=subprocess.DEVNULL)
try:
    def request(method, path, body=b'', content='application/json'):
        c = http.client.HTTPConnection('127.0.0.1', url.port, timeout=30)
        c.request(method, path, body, {'X-Torito-Token':url.fragment, 'Content-Type':content})
        r = c.getresponse()
        data = r.read()
        c.close()
        assert r.status == 200, (r.status, data)
        return json.loads(data)
    with open(sys.argv[3], 'rb') as f:
        pe = f.read()
    body = b'--x\r\nContent-Disposition: form-data; name="binary"; filename="sample.exe"\r\nContent-Type: application/octet-stream\r\n\r\n' + pe + b'\r\n--x--\r\n'
    request('POST', '/api/load', body, 'multipart/form-data; boundary=x')
    status = request('GET', '/api/status')
    assert status['state'] == 'loaded' and status['vfs'], status
    # A different program must load over the previous upload, then the original again.
    request('POST', '/api/load', body.replace(pe, pe + b'\0'), 'multipart/form-data; boundary=x')
    request('POST', '/api/load', body, 'multipart/form-data; boundary=x')
    def breakpoint(data):
        return request('POST', '/api/breakpoints', json.dumps(data).encode())
    assert 'kernel32!CreateFileW' in breakpoint({'action': 'add', 'type': 'api', 'module': 'kernel32', 'function': 'CreateFileW'})['api']
    assert breakpoint({'action': 'remove', 'type': 'api', 'module': 'kernel32', 'function': 'CreateFileW'})['api'] == []
    assert '0x1234' in breakpoint({'action': 'add', 'type': 'code', 'address': '0x1234'})['code']
    assert breakpoint({'action': 'remove', 'type': 'code', 'address': '0x1234'})['code'] == []
    for kind, field in [('tls', 'tls'), ('any-api', 'anyApi')]:
        assert breakpoint({'action': 'add', 'type': kind})[field]
        assert not breakpoint({'action': 'remove', 'type': kind})[field]
    import threading
    events = []
    def read_events():
        c = http.client.HTTPConnection('127.0.0.1', url.port, timeout=30)
        c.request('GET', '/api/events', headers={'Cookie': 'torito=' + url.fragment})
        response = c.getresponse()
        while True:
            line = response.readline()
            if not line:
                break
            if line.startswith(b'data: '):
                events.append(json.loads(line[6:]))
    threading.Thread(target=read_events, daemon=True).start()
    for _ in range(100):
        relocated = [json.loads(e['detail']) for e in events if 'MODULE_RELOCATION' in e.get('detail', '')]
        if relocated:
            break
        time.sleep(.05)
    assert relocated, events
    entry = relocated[0]['imageBase'] + 0x1000
    target = hex(entry + 5)
    breakpoint({'action': 'add', 'type': 'code', 'address': target})
    request('POST', '/api/run', b'{"seconds": 30}')
    def wait_state(expected):
        for _ in range(200):
            status = request('GET', '/api/status')
            if status['state'] == expected:
                return status
            time.sleep(.05)
        raise AssertionError((expected, status, events))
    def debug(body):
        return request('POST', '/api/debugger', json.dumps(body).encode())
    wait_state('paused')
    for _ in range(100):
        if any('code breakpoint hit' in e.get('text', '').lower() for e in events):
            break
        time.sleep(.05)
    assert any('code breakpoint hit' in e.get('text', '').lower() for e in events), events
    view = debug({'action': 'inspect'})
    assert int(view['registers']['RIP'], 16) == entry + 5, view['registers']
    assert int(view['registers']['RAX'], 16) == 11, view['registers']
    debug({'action': 'write-register', 'name': 'RAX', 'value': '2a'})
    assert int(debug({'action': 'inspect'})['registers']['RAX'], 16) == 42
    original = debug({'action': 'memory', 'address': target, 'size': 1})['memory']
    debug({'action': 'write-memory', 'address': target[2:], 'bytes': '90'})
    assert debug({'action': 'memory', 'address': target, 'size': 1})['memory'].lower() == '90'
    debug({'action': 'write-memory', 'address': target[2:], 'bytes': original})
    for edit in [
        {'action': 'write-memory', 'address': target[2:], 'bytes': '1'},
        {'action': 'write-memory', 'address': target[2:], 'bytes': 'aa' * 4097},
        {'action': 'write-register', 'name': 'NOT_A_REGISTER', 'value': '1'},
        {'action': 'write-register', 'name': 'RAX', 'value': '1' * 17},
    ]:
        c = http.client.HTTPConnection('127.0.0.1', url.port, timeout=10)
        c.request('POST', '/api/debugger', json.dumps(edit), {'X-Torito-Token': url.fragment, 'Content-Type': 'application/json'})
        response = c.getresponse()
        assert response.status == 400, (edit, response.status, response.read())
        response.read()
        c.close()
    request('POST', '/api/step')
    wait_state('paused')
    captured = debug({'action': 'inspect'})['registers']
    assert int(captured['RIP'], 16) == entry + 6, captured
    snapshot = debug({'action': 'capture'})['snapshots'][0]
    request('POST', '/api/step')
    wait_state('paused')
    stepped = debug({'action': 'inspect'})['registers']
    assert stepped['RIP'] != captured['RIP'] or stepped['RAX'] != captured['RAX'], stepped
    restored = debug({'action': 'restore', 'id': snapshot})['registers']
    assert restored['RIP'] == captured['RIP'] and restored['RAX'] == captured['RAX'], restored
    for address, size in [(target, 4097), ('0xnope', 16), ('0x', 16), ('0xffffffffffffffff', 2), (target, 0)]:
        c = http.client.HTTPConnection('127.0.0.1', url.port, timeout=10)
        c.request('POST', '/api/debugger', json.dumps({'action': 'memory', 'address': address, 'size': size}), {'X-Torito-Token': url.fragment, 'Content-Type': 'application/json'})
        response = c.getresponse()
        assert response.status == 400, (address, size, response.status, response.read())
        response.read()
        c.close()
    c = http.client.HTTPConnection('127.0.0.1', url.port, timeout=10)
    c.request('POST', '/api/breakpoints', json.dumps({'action': 'add', 'type': 'code', 'address': '0xgarbage'}), {'X-Torito-Token': url.fragment, 'Content-Type': 'application/json'})
    response = c.getresponse()
    assert response.status == 400
    response.read()
    c.close()
    breakpoint({'action': 'remove', 'type': 'code', 'address': target})
    request('POST', '/api/resume')
    wait_state('finished')

finally:
    p.terminate()
    p.wait(timeout=20)
    vfs.cleanup()
