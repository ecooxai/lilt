"""One build key; sign only pinned generated packets; never persist the secret."""
import ctypes as C,os,json
import corpus
PIN='211ccbcadbae6d2c212a930dc47242c91c27b8ead62f6fc26d314ce6d1fb0131'
PIN_CHECK='6961e6813d66d47287a24b03b3a49b7cd406a4f8d01d6cafee0640c048bf45c7'
def generate(*,checked=False):
    if checked:
        import check.cohort as fixed
        expected=PIN_CHECK
    else:
        fixed=corpus
        expected=PIN
    if fixed.corpus_hash()!=expected:raise RuntimeError('unexpected fixture set')
    ROOT=fixed.ROOT;CORPUS=fixed.CORPUS;make=fixed.make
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
