import sys,os
root=os.path.dirname(os.path.abspath(__file__))
html=open(os.path.join(root,'../../main/portal.html')).read()
mock=open(os.path.join(root,'mock.js')).read()
out=html.replace('<script>\n(function(){','<script>/* PREVIEW ONLY: mocked Orvo API */\n'+mock+'</script>\n<script>\n(function(){',1)
assert out!=html
open(sys.argv[1],'w').write(out)
