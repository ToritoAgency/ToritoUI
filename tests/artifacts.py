import hashlib
import http.client
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time
from login import start

with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    exe, dll = root / 'fixture.exe', root / 'kernel32.dll'
    subprocess.run([sys.argv[2], exe, dll], check=True)
    system = root / 'vfs/C/Windows/System32'
    system.mkdir(parents=True)
    shutil.copy(dll, system / 'kernel32.dll')
    process, url = start([sys.argv[1], '--vfs', str(root / 'vfs')], stderr=subprocess.DEVNULL)
    try:
        def request(method, path, body=b'', content='application/json'):
            conn = http.client.HTTPConnection('127.0.0.1', url.port, timeout=30)
            conn.request(method, path, body, {'X-Torito-Token': url.fragment, 'Content-Type': content})
            response = conn.getresponse()
            result = response.read()
            headers = dict(response.getheaders())
            status = response.status
            conn.close()
            return status, headers, result
        pe = exe.read_bytes()
        body = b'--x\r\nContent-Disposition: form-data; name="binary"; filename="fixture.exe"\r\n\r\n' + pe + b'\r\n--x--\r\n'
        assert request('POST', '/api/load', body, 'multipart/form-data; boundary=x')[0] == 200
        assert request('POST', '/api/run', b'{"seconds":30}')[0] == 200
        for _ in range(400):
            state = json.loads(request('GET', '/api/status')[2])['state']
            if state in ('finished', 'error'): break
            time.sleep(.025)
        assert state == 'finished', state
        collection = json.loads(request('GET', '/api/artifacts')[2])
        artifacts = collection['artifacts']
        assert len(artifacts) == collection['maxCount'] == 64, collection
        assert sum(a['size'] for a in artifacts) <= collection['maxBytes']
        item = artifacts[0]
        status, headers, content = request('GET', '/api/artifacts/' + item['id'])
        assert status == 200 and content == b'hello!', (status, content)
        assert item['size'] == len(content) and item['sha256'] == hashlib.sha256(content).hexdigest()
        assert headers['Content-Type'] == 'application/octet-stream'
        assert headers['Content-Disposition'].startswith('attachment;')
        assert headers['X-Content-Type-Options'] == 'nosniff'
        for path in ['/api/artifacts/99999', '/api/artifacts/..%2f1', '/api/artifacts/%2e%2e']:
            assert request('GET', path)[0] != 200, path
        assert request('POST', '/api/load', body, 'multipart/form-data; boundary=x')[0] == 200
        assert json.loads(request('GET', '/api/artifacts')[2])['artifacts'] == []
        subprocess.run([sys.argv[2], exe, dll, 'large'], check=True)
        pe = exe.read_bytes()
        body = b'--x\r\nContent-Disposition: form-data; name="binary"; filename="fixture.exe"\r\n\r\n' + pe + b'\r\n--x--\r\n'
        assert request('POST', '/api/load', body, 'multipart/form-data; boundary=x')[0] == 200
        assert request('POST', '/api/run', b'{"seconds":30}')[0] == 200
        for _ in range(400):
            state = json.loads(request('GET', '/api/status')[2])['state']
            if state in ('finished', 'error'): break
            time.sleep(.025)
        assert state == 'finished', state
        collection = json.loads(request('GET', '/api/artifacts')[2])
        assert len(collection['artifacts']) == 4, collection
        assert sum(a['size'] for a in collection['artifacts']) == collection['maxBytes'] == 16 * 1024 * 1024
        subprocess.run([sys.argv[2], exe, dll, 'unpack'], check=True)
        shutil.copy(dll, system / 'kernel32.dll')
        pe = exe.read_bytes()
        body = b'--x\r\nContent-Disposition: form-data; name="binary"; filename="fixture.exe"\r\n\r\n' + pe + b'\r\n--x--\r\n'
        assert request('POST', '/api/load', body, 'multipart/form-data; boundary=x')[0] == 200
        assert request('POST', '/api/unpack', b'{"enabled":true}')[0] == 200
        assert request('POST', '/api/run', b'{"seconds":30}')[0] == 200
        for _ in range(400):
            state = json.loads(request('GET', '/api/status')[2])['state']
            if state in ('paused', 'finished', 'error'): break
            time.sleep(.025)
        assert state == 'paused', state
        artifacts = json.loads(request('GET', '/api/artifacts')[2])['artifacts']
        assert any(a['name'].startswith('dump-') for a in artifacts), artifacts
        assert request('POST', '/api/resume')[0] == 200
    finally:
        process.terminate()
        process.wait(timeout=20)
