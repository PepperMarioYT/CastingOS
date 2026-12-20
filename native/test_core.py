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
