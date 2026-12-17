import http.client
import json
import subprocess
import sys
import tempfile
import shutil
import urllib.parse
import threading
import time
from pathlib import Path
from login import start

with tempfile.TemporaryDirectory() as directory:
    vfs = Path(directory) / 'vfs'
    system = vfs / 'C/Windows/System32'
    system.mkdir(parents=True)
    shutil.copy(Path(sys.argv[3]), system / 'kernel32.dll')
    overrides = Path(directory) / 'overrides'
    process, url = start([sys.argv[1], '--hooks', str(overrides), '--vfs', str(vfs)], stderr=subprocess.PIPE)
    try:
        def request(method, path, body=None):
            conn = http.client.HTTPConnection('127.0.0.1', url.port, timeout=30)
            conn.request(method, path, json.dumps(body) if body is not None else None, {'X-Torito-Token': url.fragment, 'Content-Type': 'application/json'})
            response = conn.getresponse()
            result = json.loads(response.read())
            status = response.status
            conn.close()
            return status, result
        status, entries = request('GET', '/api/hooks')
        assert status == 200 and any(e['name'] == 'kernel32!GetACP' and e['kind'] == 'Lua' for e in entries)
        name = 'kernel32!GetACP'
        status, detail = request('GET', '/api/hooks?name=' + urllib.parse.quote(name))
        assert status == 200 and 'GetACP' in detail['builtin'] and not detail['modified']
        events = []
        def stream():
            conn = http.client.HTTPConnection('127.0.0.1', url.port, timeout=30)
            conn.request('GET', '/api/events', headers={'Cookie': 'torito=' + url.fragment})
            response = conn.getresponse()
            while True:
                line = response.readline()
                if not line: return
                if line.startswith(b'data: '): events.append(json.loads(line[6:]))
        threading.Thread(target=stream, daemon=True).start()
        def observed(override=None):
            before = len(events)
            pe = Path(sys.argv[2]).read_bytes()
            body = b'--x\r\nContent-Disposition: form-data; name="binary"; filename="fixture.exe"\r\n\r\n' + pe + b'\r\n--x--\r\n'
            conn = http.client.HTTPConnection('127.0.0.1', url.port, timeout=30)
            conn.request('POST', '/api/load', body, {'X-Torito-Token': url.fragment, 'Content-Type': 'multipart/form-data; boundary=x'})
            response = conn.getresponse(); assert response.status == 200, response.read(); response.read(); conn.close()
            for _ in range(200):
                relocated = [json.loads(e['detail']) for e in events[before:] if 'MODULE_RELOCATION' in e.get('detail', '')]
                if relocated: break
                time.sleep(.025)
            assert relocated
            address = hex(relocated[0]['imageBase'] + 0x1011)
            assert request('POST', '/api/breakpoints', {'action': 'add', 'type': 'code', 'address': address})[0] == 200
            if override is not None:
                assert request('POST', '/api/breakpoints', {'action': 'add', 'type': 'api', 'module': 'kernel32', 'function': 'GetACP'})[0] == 200
            assert request('POST', '/api/run', {'seconds': 30})[0] == 200
            for _ in range(200):
                state = request('GET', '/api/status')[1]['state']
                if state == 'paused': break
                time.sleep(.025)
            assert state == 'paused', state
            if override is not None:
                status, result = request('POST', '/api/debugger', {'action': 'override-return', 'value': format(override, 'x')})
                assert status == 200, result
                assert request('POST', '/api/debugger', {'action': 'override-argument', 'index': 0, 'value': '1'})[0] == 200
                assert request('POST', '/api/resume', {})[0] == 200
                for _ in range(200):
                    state = request('GET', '/api/status')[1]['state']
                    if state == 'paused': break
                    time.sleep(.025)
                assert state == 'paused', state
            status, result = request('POST', '/api/debugger', {'action': 'override-return', 'value': '2a'})
            assert status == 400, result
            status, view = request('POST', '/api/debugger', {'action': 'inspect'})
            assert status == 200, view
            result = int(view['registers']['RAX'], 16)
            request('POST', '/api/stop', {})
            return result
        assert observed() == 1252
        assert observed(4242) == 4242
        source = 'torito.wrap("kernel32!GetACP", function(proc) return 777 end)'
        assert request('POST', '/api/hooks', {'name': name, 'source': source})[0] == 200
        assert request('GET', '/api/hooks?name=' + urllib.parse.quote(name))[1]['source'] == source
        assert observed() == 777
        status, error = request('POST', '/api/hooks', {'name': name, 'source': 'local x =\nend'})
        assert status == 400 and ':2:' in error['error'], error
        assert request('GET', '/api/hooks?name=' + urllib.parse.quote(name))[1]['source'] == source
        for bad in ['../GetACP', 'kernel32!../../oops', 'unknown!name']:
            assert request('POST', '/api/hooks', {'name': bad, 'source': source})[0] == 400
            assert request('GET', '/api/hooks?name=' + urllib.parse.quote(bad))[0] == 400
        assert request('POST', '/api/hooks', {'name': name, 'source': None})[0] == 200
        assert not request('GET', '/api/hooks?name=' + urllib.parse.quote(name))[1]['modified']
        assert observed() == 1252
        assert list(overrides.iterdir()) == []
    finally:
        process.terminate()
        process.wait(timeout=20)
