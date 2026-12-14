"""Local project CSP controls, not WPT or site content."""
import base64, hashlib, html, io
from PIL import Image

COLORS={'sheet':'#184cce','elem':'#16a44a','attr':'#ac39bf','image':'#df7526'}
CSS='width:72px;height:40px;background-color:'
SHEET='#ext{'+CSS+COLORS['sheet']+';}'
ELEM='#embedded{'+CSS+COLORS['elem']+';}'
ATTR=CSS+COLORS['attr']+';'
NONCE='mRM8dJLGJUZyit5B5y+XLA=='   # fixture constant only
def hash_token(source,algorithm):
    return "'"+algorithm+'-'+base64.b64encode(hashlib.new(algorithm,source.encode()).digest()).decode()+"'"
def png():
    out=io.BytesIO()
    Image.new('RGB',(72,40),COLORS['image']).save(out,format='PNG')
    return out.getvalue()

def fixtures():
    h256=hash_token(ELEM,'sha256')
    h384=hash_token(ATTR,'sha384')
    h512=hash_token(ELEM,'sha512')
    same="default-src 'self'"
    open_styles="style-src 'self' 'unsafe-inline'"
    deny="default-src 'none'"
    blocks="style-src-elem 'none'; style-src-attr 'none'"
    nonce="style-src-elem 'nonce-"+NONCE+"'"
    policies=[
        # name, one or more headers, meta, expected sheet/element/attribute/image
        ('plain', [], '', '1111'),
        ('closed', [deny], '', '0000'),
        ('self', [same], '', '1001'),
        ('external', [deny+"; style-src 'self'"], '', '1000'),
        ('element', [deny+"; style-src-elem 'unsafe-inline'"], '', '0100'),
        ('attribute', [deny+"; style-src-attr 'unsafe-inline'"], '', '0010'),
        ('image', [deny+"; img-src 'self'"], '', '0001'),
        ('elem-priority', [open_styles+"; style-src-elem 'none'"], '', '0011'),
        ('attr-priority', [open_styles+"; style-src-attr 'none'"], '', '1101'),
        ('nonce', [deny+"; "+nonce], '', '0100'),
        ('hash256', [deny+"; style-src "+h256], '', '0100'),
        ('hash512', [deny+"; style-src-elem "+h512], '', '0100'),
        ('attribute-hash', [deny+"; style-src-attr 'unsafe-hashes' "+h384], '', '0010'),
        ('attribute-hash-alone', [deny+"; style-src-attr "+h384], '', '0000'),
        ('hash-pair', [same+"; style-src 'unsafe-hashes' "+h256+' '+h384], '', '0111'),
        ('combined', [open_styles+", img-src 'none'; style-src-attr 'none'"], '', '1100'),
        ('multiple-fields', [same,open_styles+"; img-src 'none'"], '', '1000'),
        ('meta', [open_styles], blocks+"; img-src 'none'", '0000'),
        ('meta-hash', [open_styles], deny+"; style-src-elem "+h256, '0100'),
        ('meta-only', [], same+"; style-src-attr 'unsafe-inline'", '1011'),
    ]
    out=[]
    for name,headers,meta,bits in policies:
        rule='<meta http-equiv="Content-Security-Policy" content="'+html.escape(meta,quote=False)+'">' if meta else ''
        text=('<!doctype html><html><head><meta charset="utf-8"><title>policy-'+name+'</title>'+rule+
            '<link rel="stylesheet" href="sheet.css"><style nonce="'+NONCE+'">'+ELEM+'</style>'+
            '</head><body><p>POLICY MODE</p><div id="ext"></div><div id="embedded"></div>'+
            '<div style="'+ATTR+'"></div><img width="72" height="40" alt="" src="marker.png"></body></html>')
        out.append(dict(name=name,headers=headers,meta=meta,html=text,expected=bits))
    return out
