"""Verify the native sender wire bytes against an independent mock receiver."""
import socket, struct, subprocess, sys
with socket.socket() as server:
    server.bind(("127.0.0.1", 0))
    server.listen(1)
    server.settimeout(7)
    p=subprocess.Popen([sys.argv[1], str(server.getsockname()[1])])
    try:
        with server.accept()[0] as conn:
            conn.settimeout(5)
            def read(n):
                data=b""
                while len(data)<n:
                    chunk=conn.recv(n-len(data))
                    assert chunk
                    data+=chunk
                return data
            assert read(12)==b"KVC201234567"
            conn.sendall(b"OK2!"+struct.pack("!I",17))
            assert read(13)==struct.pack("!4sHHIB",b"FLW2",0,0,1,1)
            conn.sendall(b"FMT2"+struct.pack("!HH",854,480))
            assert read(12)==struct.pack("!4sHHI",b"JPG2",854,480,4)
            assert read(4)==b"\xff\xd8\xff\xd9"
            conn.sendall(b"ACK2"+struct.pack("!I",1))
        assert p.wait(timeout=5)==0
    finally:
        if p.poll() is None:
            p.kill()
            p.wait()
print("Native sender wire test passed.")

# Media uses its own wire protocol. Test approvals, exact bytes and rejection
# with a disposable file; no desktop capture or real receiver is needed.
import tempfile, pathlib
tmp_root=pathlib.Path.cwd()/'.tmp';tmp_root.mkdir(exist_ok=True)
with tempfile.TemporaryDirectory(dir=tmp_root) as t:
    photo=pathlib.Path(t)/"photo.png"
    payload=b"\x89PNG\r\n\x1a\n"+bytes(range(255))*400
    photo.write_bytes(payload)
    for approve in (True,False):
        with socket.socket() as server:
            server.bind(("127.0.0.1",0));server.listen(1);server.settimeout(7)
            p=subprocess.Popen([sys.argv[1],"share",str(server.getsockname()[1]),str(photo)])
            try:
                with server.accept()[0] as conn:
                    conn.settimeout(5)
                    def read(n):
                        data=b""
                        while len(data)<n:
                            chunk=conn.recv(n-len(data));assert chunk
                            data+=chunk
                        return data
                    assert read(22)==struct.pack("!4s8sQH",b"KMS1",b"01234567",len(payload),len(photo.name))
                    assert read(len(photo.name))==photo.name.encode()
                    conn.sendall(b"A" if approve else b"D")
                    if approve:
                        assert read(len(payload))==payload
                        conn.sendall(b"S")
                    else:
                        assert conn.recv(1)==b""
                assert p.wait(timeout=5)==(0 if approve else 2)
            finally:
                if p.poll() is None:p.kill();p.wait()
print("Native media transfer approval, exact bytes and refusal passed.")
