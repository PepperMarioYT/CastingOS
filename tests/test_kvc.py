import socket, subprocess, struct, zlib, sys
from pathlib import Path
def main(probe):
    with socket.socket() as sock:
        sock.bind(("127.0.0.1",0))
        port=sock.getsockname()[1]
    p=subprocess.Popen([probe,str(port)],stdout=subprocess.PIPE,text=True)
    try:
        first=p.stdout.readline().strip()
        assert first.startswith("PIN "),first
        with socket.create_connection(("127.0.0.1",port),timeout=2) as s:
            hello=b"KVC1"+first.split()[1].encode()
            s.sendall(hello[:3]);s.sendall(hello[3:]);assert s.recv(4)==b"OKAY"
            payload=zlib.compress(bytes([5,100,200])*64)
            frame=struct.pack("!4sHHI",b"FRM1",8,8,len(payload))+payload
            s.sendall(frame[:7]);s.sendall(frame[7:])
            assert p.stdout.readline().strip()=="FRAME 8 8 5 100 200"
        assert p.wait(timeout=3)==0
        print("KVMCast loopback handshake + fragmented RGB frame: passed")
    finally:
        if p.poll() is None:p.kill();p.wait()
if __name__=="__main__":main(sys.argv[1])
