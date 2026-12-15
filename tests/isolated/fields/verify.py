#!/usr/bin/python3
"""One controlled TLS gate. No user-supplied address, command or external bytes."""
from contextlib import ExitStack
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from pathlib import Path
from threading import Thread
import hashlib,json,os,struct,sys,tempfile
import host
from host import HERE,ROOT,require,identities,setup,issue,receive,check,inspect
sys.path.insert(0,str(HERE.parents[1]))
from trial_network import test_context

P1="default-src 'none'; script-src 'nonce-Qmx1ZQ==' 'strict-dynamic'; object-src 'none'"
P2="script-src 'self' 'nonce-Qmx1ZQ=='; connect-src 'none'"
P3="require-trusted-types-for 'script'; trusted-types note"
META='<meta http-equiv="Content-Security-Policy" content="script-src \'nonce-Qmx1ZQ==\'">'
TYPE='Text/HTML; Charset="UTF-8"'
TARGET='/watch?v=aqz-KE-bpKQ'
CSP='Content-Security-Policy'
def document(case):
    large=case=='long'
    meta=META if large else ''
    pieces=['<!DOCTYPE html><html><head><title>Synthetic</title>',meta]
    for i in range(1,50 if large else (98 if case=='slot cap' else 6)):
        if i==3:pieces.append('</head><body><article>')
        if i==3 and case=='late policy':pieces.append(META)
        if i in (3,9):
            pieces.append('<script type="application/json">{"state":"'+('z'*(196608 if large else 10))+'"}</script>')
        elif i in (2,4,6,8,10,12,14):
            name='boot' if i==4 else f'system{i}.js'
            pieces.append(f'<script nonce="Qmx1ZQ==" src="/{name}"></script>')
        else:
            marker='ZXJy' if case=='nonce' and i==5 else 'Qmx1ZQ=='
            extra=' nonce="ZXJy"' if case=='duplicate attribute' and i==1 else ''
            if case=='module' and i==5:extra=' type="module"'
            pieces.append(f'<script nonce="{marker}"{extra}>/*'+('t'*(25000 if large else 1))+'*/document.title="never";</script>')
    pieces.append('<img src="/also-not-requested"></article></body></html>')
    body=''.join(pieces).encode()
    if case=='utf8':body+=b'\xff'
    policies=(P1,P2,P3)
    if case=='one list':policies=(', '.join(policies),)
    if case=='directive':policies+=( "report-uri /ignored", )
    if case=='expression':policies=(P1+"; base-uri 'self'",P2.replace("'self'","'unsafe-inline'"),P3)
    if case=='layer':policies+=( "script-src 'nonce-Tm8='", )
    if case=='field cap':policies=(P1,)*17
    if case=='report only':policies=()
    if case=='empty':policies+=('',)
    return body,policies

class Handler(BaseHTTPRequestHandler):
    protocol_version='HTTP/1.1'
    def log_message(self,*args):pass
    def do_GET(self):
        s=self.server;case=s.case
        s.log.append(case)
        if self.path!=TARGET or self.headers.get('Accept-Encoding')!='identity' or self.headers.get('Host')!=f'127.0.0.1:{s.server_port}' or any(
            key in self.headers for key in ('Cookie','Authorization','Proxy-Authorization','Referer','Range')):
            s.bad=True;self.send_error(400);return
        body,policies=s.response
        self.send_response(302 if case=='redirect' else 200)
        self.send_header('Connection','close')
        if case=='redirect':self.send_header('Location','/not-allowed')
        if case=='encoding':self.send_header('Content-Encoding','gzip')
        if case=='refresh':self.send_header('Refresh','0; url=/not-allowed')
        if case=='trailer':self.send_header('Trailer',CSP)
        ct={'mime':'application/json; charset=UTF-8','charset':'text/html; charset=ascii',
            'ambiguous':TYPE+'; charset=UTF-8','no charset':'text/html'}.get(case,TYPE)
        self.send_header('Content-Type',ct)
        if case=='duplicate type':self.send_header('Content-Type',ct)
        self.send_header(CSP+'-Report-Only',"script-src 'none'")
        for i,v in enumerate(policies):
            self.send_header(CSP if i%2==0 else CSP.lower(),v)
        if case in ('chunked','unannounced trailer','chunk extension','mixed framing'):
            self.send_header('Transfer-Encoding','chunked')
            if case=='mixed framing':self.send_header('Content-Length',str(len(body)))
        elif case!='no framing':
            length=len(body)+int(case=='short body')
            self.send_header('Content-Length',str(2**21 if case=='envelope cap' else length))
            if case=='duplicate length':self.send_header('Content-Length',str(length))
        try:
            self.end_headers()
            if case in ('chunked','unannounced trailer','chunk extension'):
                for block in (body[:58],body[58:]):
                    ext=b';opt=1' if case=='chunk extension' else b''
                    self.wfile.write(b'%x'%len(block)+ext+b'\r\n'+block+b'\r\n')
                tail=b"Content-Security-Policy: script-src 'none'\r\n" if case=='unannounced trailer' else b''
                self.wfile.write(b'0\r\n'+tail+b'\r\n')
            else:self.wfile.write(body)
        except (BrokenPipeError,ConnectionResetError):pass
        self.close_connection=True

def exact(data,body,policies,port,chunked):
    # Only the private tests know the authored bytes. Neither C image does.
    url=f'https://127.0.0.1:{port}{TARGET}'.encode()
    frame=b'chunked' if chunked else str(len(body)).encode()
    fields=[s.encode() for s in policies]
    words=struct.unpack_from('<28I',data,24)
    require(words[5:11]==(len(url),len(TYPE),0 if chunked else len(frame),
                          len(frame) if chunked else 0,len(body),len(fields)),'lengths')
    require(words[11:11+len(fields)]==tuple(map(len,fields)),'preserve boundaries')
    require(data[136:-32]==url+TYPE.encode()+frame+b''.join(fields)+body,'preserve response bytes')
def challenge(data,port,pins,cmd,due,lease):
    # Recompute the transport checksum on an invented invalid type. Its
    # presence must not replace the independent guest grammar check.
    changed=data[:-32].replace(b'UTF-8',b'UTF-9',1)
    malformed=changed+hashlib.sha256(changed).digest()
    require(inspect(malformed,port,pins,cmd,due,lease)['status']=='envelope','inner type')
    for packet,identity in ((bytearray(data),lease),(data,lease[:-1]+bytes([lease[-1]^1])),
                            (data[:-1],lease),(data[:-1]+bytes([data[-1]^1]),lease)):
        try:check(packet,port,identity)
        except RuntimeError:pass
        else:raise RuntimeError('supervisor accepted malformed handoff')
def main():
    strict=sys.argv[1:]==['--framed']
    require(len(sys.argv)==1 or strict,'private cases only')
    if strict:host.COLLECT=ROOT/'strict-loop'
    pins,cmd=setup()
    accepted=('long','short','one list','chunked')
    declines={'nonce':'unsupported policy','directive':'unsupported policy','expression':'unsupported policy',
              'layer':'unsupported policy','late policy':'structure','module':'unsupported script',
              'slot cap':'capacity','duplicate attribute':'structure'}
    refused=('redirect','refresh','encoding','trailer','mime','charset','no charset','ambiguous',
             'duplicate type','utf8','no framing','short body','envelope cap','report only','field cap','empty')
    if strict:refused+=('unannounced trailer','chunk extension','duplicate length','mixed framing')
    cases=(*accepted,*declines,*refused)
    with ExitStack() as stack:
        work=Path(stack.enter_context(tempfile.TemporaryDirectory(dir='tmp'))).resolve()
        context=test_context(work)
        s=stack.enter_context(ThreadingHTTPServer(('127.0.0.1',0),Handler))
        s.socket=context.wrap_socket(s.socket,server_side=True)
        s.log=[];s.bad=False
        t=Thread(target=s.serve_forever,daemon=True);t.start();stack.callback(t.join,2);stack.callback(s.shutdown)
        port=s.server_port
        rows=[]
        for i,case in enumerate(cases):
            s.case=case;s.response=document(case)
            due,lease=issue()
            code,data=receive(port,work/'root.pem',work,pins,due,lease)
            require(not s.bad and s.log==list(cases[:i+1]),(case,'unexpected request',code,len(s.log)))
            if case in refused:
                require(code in (6,8,9) and data is None,(case,'collector must decline',code))
                row={'status':'collector refusal','code':code}
            else:
                require(code==0,(case,'collection',code))
                exact(data,*s.response,port,case=='chunked')
                row=inspect(data,port,pins,cmd,due,lease)
                require(row['status']==declines.get(case,'reviewed'),(case,row))
                if case in accepted:
                    primary=case=='long'
                    require((row['fields'],row['layers'],row['meta'])==
                            (1 if case=='one list' else 3,4 if primary else 3,int(primary)),'layer count')
                    require((row['slots'],row['external'],row['inline'],row['state'],row['non_js_shape'],
                             row['js_path_shape'],row['other_shape'])==
                            ((49,7,40,2,1,6,0) if primary else (5,2,2,1,1,1,0)),'slot records')
                    require(row['compiled']==row['required']==(47 if primary else 4),'typed profiles')
                if case=='nonce':require(row['first_slot']==5 and row['compiled']==3,'original ordinal')
                if case=='directive':require(row['directive_mask']==1 and not row['compiled'],'directive')
                if case=='expression':require(row['source_mask']==1 and not row['compiled'],'source vocabulary')
                if case=='layer':require(row['first_slot']==1 and not row['compiled'],'layer conflict')
                if case=='short':challenge(data,port,pins,cmd,due,lease)
            rows.append(dict(case=case,**row))
            print('ok',case,row['status'],flush=True)
        require(not s.bad and s.log==list(cases),'exactly one private GET each')
    require(identities()==pins,'changed images')
    result=dict(scope='Private loopback TLS only, one document per process, no VM or viewer. No live-site evidence.',
                binaries=pins,requests=len(cases),complete=len(accepted),declined=len(declines),refused=len(refused),
                receipt_checks=5,receivers_reaped=len(accepted)+len(declines)+1,external_bytes=None,packed_total=None,
                assets=0,attempts=0,rows=rows)
    (ROOT/('strict.json' if strict else 'report.json')).write_text(json.dumps(result,indent=2)+'\n')
    print('PASS',len(cases),'private TLS documents, 5 receipt checks, no programs/assets, external lengths unknown')
if __name__=='__main__':main()
