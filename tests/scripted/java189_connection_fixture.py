"""Private loopback fixture for protocol 47, no Microsoft tokens or public servers."""
import socket, subprocess, sys, struct, zlib, hashlib

def var(n):
    out=bytearray()
    while n>=128:
        out.append((n&127)|128);n>>=7
    out.append(n);return bytes(out)
def text(s):
    b=s.encode();return var(len(b))+b
def frame(pid,data=b'',threshold=-1):
    p=var(pid)+data
    if threshold>=0:p=(var(len(p))+zlib.compress(p)) if len(p)>=threshold else b'\0'+p
    return var(len(p))+p
class EncryptedSocket:
    def __init__(self, sock, key):
        from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
        self.sock=sock; cipher=Cipher(algorithms.AES(key), modes.CFB8(key))
        self.enc=cipher.encryptor();self.dec=cipher.decryptor()
    def recv(self,n): return self.dec.update(self.sock.recv(n))
    def sendall(self,b): self.sock.sendall(self.enc.update(b))

def read_exact(c,n):
    out=b''
    while len(out)<n:
        b=c.recv(n-len(out));assert b;out+=b
    return out
def read_var(c):
    n=0
    for i in range(5):
        b=read_exact(c,1)[0];n|=(b&127)<<(i*7)
        if b<128:return n
    raise ValueError('bad VarInt')
def read_frame(c):return read_exact(c,read_var(c))
def fixture(online):
    with socket.socket() as server:
        server.bind(('127.0.0.1',0));server.listen();port=server.getsockname()[1]
        proc=subprocess.Popen([sys.argv[1],str(port)]+(['online'] if online else []), stdout=subprocess.PIPE, text=True)
        try:
            server.settimeout(10)
            conn,_=server.accept()
            with conn:
                conn.settimeout(10)
                assert read_frame(conn)==b'\0'+var(47)+text('127.0.0.1')+struct.pack('>H',port)+b'\2'
                assert read_frame(conn)==b'\0'+text('Perlin')
                transport=conn
                if online:
                    from cryptography.hazmat.primitives.asymmetric import rsa, padding
                    from cryptography.hazmat.primitives import serialization
                    import io
                    private=rsa.generate_private_key(public_exponent=65537,key_size=1024)
                    pub=private.public_key().public_bytes(serialization.Encoding.DER,serialization.PublicFormat.SubjectPublicKeyInfo)
                    token=b'\xde\xad\xbe\xef'
                    request=frame(1,text('')+var(len(pub))+pub+var(len(token))+token)
                    for i in range(0,len(request),3):conn.sendall(request[i:i+3])
                    class Stream:
                        def __init__(self,b):self.file=io.BytesIO(b)
                        def recv(self,n):return self.file.read(n)
                    reply=Stream(read_frame(conn));assert read_var(reply)==1
                    secret=private.decrypt(read_exact(reply,read_var(reply)),padding.PKCS1v15())
                    verify=private.decrypt(read_exact(reply,read_var(reply)),padding.PKCS1v15())
                    assert len(secret)==16 and verify==token and not reply.recv(1)
                    expected=format(int.from_bytes(hashlib.sha1(secret+pub).digest(),'big',signed=True),'x')
                    transport=EncryptedSocket(conn,secret)
                # A proxy may send RESET (21) rather than a palette color, and a
                # subsequent malformed presentation packet must not end the session.
                team=text('team')+b'\x00'+text('Team')+text('[R] ')+text(' !')+b'\x03'+text('always')+b'\x15'+var(1)+text('Player')
                malformed=text('team')+b'\x03'+var(1)  # missing member name
                packets=frame(3,var(16))+frame(2,text('12345678-1234-1234-1234-123456789012')+text('Perlin'),16)+frame(1,struct.pack('>I',1234),16)+frame(62,team,16)+frame(62,malformed,16)+frame(0x46,var(0),16)+frame(0x46,var(0xffffffff),0)+frame(0,var(123456))
                for i in range(0,len(packets),7):transport.sendall(packets[i:i+7])
                assert read_frame(transport)==b'\0'+var(123456)
            out,_=proc.communicate(timeout=10)
            assert proc.returncode==0,out
            if online:assert 'Session hash: '+expected in out, out
            print(out.strip())
        finally:
            if proc.poll() is None:proc.kill();proc.wait()

fixture(False)
try:
    import cryptography
except ImportError:
    print('Encrypted fixture skipped: optional Python cryptography package unavailable')
else:
    fixture(True)
    print('Java RSA challenge, signed session hash, play-state compression enable/disable and keepalive passed')
