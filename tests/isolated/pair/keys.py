"""One build key; sign only pinned generated packets; never persist the secret."""
import ctypes as C,os,json
from corpus import CORPUS,ROOT,make,corpus_hash
PIN='211ccbcadbae6d2c212a930dc47242c91c27b8ead62f6fc26d314ce6d1fb0131'
def generate():
    if corpus_hash()!=PIN:raise RuntimeError('unexpected fixture set')
    api=C.CDLL('libsodium.so.23')
    vk=C.create_string_buffer(32)
    key=C.create_string_buffer(64)
    if api.crypto_sign_seed_keypair(vk,key,os.urandom(32)):raise RuntimeError('test identity')
    table={}
    try:
        for i in range(1,len(CORPUS)+1):
            for role in (1,2):
                raw,_=make(i,role)
                sig=C.create_string_buffer(64)
                if api.crypto_sign_detached(sig,None,raw,C.c_ulonglong(len(raw)),key):
                    raise RuntimeError('signature')
                if api.crypto_sign_verify_detached(sig,raw,C.c_ulonglong(len(raw)),vk):
                    raise RuntimeError('signature mismatch')
                table[f'{i}-{role}']=sig.raw.hex()
    finally:
        api.sodium_memzero(key,C.c_size_t(64))
    (ROOT/'proof.json').write_text(json.dumps(table,sort_keys=True)+'\n')
    code='static const unsigned char verifier[32]={'+','.join(map(str,vk.raw))+'};\n'
    (ROOT/'pair_verifier.h').write_text(code)
    print('Sealed',len(table),'authored test packets; secret discarded')
if __name__=='__main__':generate()
