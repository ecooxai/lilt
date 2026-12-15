"""Issue a local testing identity for one immutable, generated fixture set."""
import ctypes as C,json,os,sys
from lesson import BOX,CASES,digest,metadata

PIN='9796daaccecdcd36ab987ea08181a817f1cffbd5f031192d0cc0c16b931c6053'
def main():
    if len(sys.argv)!=1 or digest()!=PIN:raise RuntimeError('unpinned fixture')
    lib=C.CDLL('libsodium.so.23')
    vk=C.create_string_buffer(32)
    key=C.create_string_buffer(64)
    if lib.crypto_sign_seed_keypair(vk,key,os.urandom(32)):raise RuntimeError('local identity')
    signed=[]
    try:
        for i in range(len(CASES)):
            message=metadata(i)[0]
            tag=C.create_string_buffer(64)
            length=C.c_ulonglong(len(message))
            if lib.crypto_sign_detached(tag,None,message,length,key):raise RuntimeError('sign')
            if lib.crypto_sign_verify_detached(tag,message,length,vk):raise RuntimeError('verify')
            signed.append(tag.raw.hex())
    finally:
        lib.sodium_memzero(key,C.c_size_t(64))
    (BOX/'lesson.proofs').write_text(json.dumps(signed)+'\n')
    (BOX/'lesson_key.h').write_text('static const unsigned char verifier[32]={'+
        ','.join(map(str,vk.raw))+'};\nenum { CASES='+str(len(signed))+' };\n')
    print('Pinned offline metadata',len(signed))
if __name__=='__main__':main()
