import hashlib,urllib.request,urllib.parse,pathlib
name="Frère_Jacques_(minor_-_major).mid"
h=hashlib.md5(name.encode()).hexdigest()
url='https://upload.wikimedia.org/wikipedia/commons/'+h[0]+'/'+h[:2]+'/'+urllib.parse.quote(name,safe="()_-")
print(url)
a=urllib.request.urlopen(urllib.request.Request(url,headers={'User-Agent':'PiarnoPractice/1.0 (Wikimedia test file)'}),timeout=12).read()
assert hashlib.sha1(a).hexdigest()=='a0561c159e974f6e1d2e0de14874c4c3ab301e98'
pathlib.Path("work/jacques.mid").write_bytes(a)
print(a[:14],[(len(x),x[4:27]) for x in a.split(b'MTrk')[1:]])
