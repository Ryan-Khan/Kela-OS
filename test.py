from preview import *
out=Image.new('RGB',(720,640))
for mode in range(2):
    ui.boot(18,42,0,20,12,2026,0)
    if mode:ui.key(9)
    def save(i,t):out.paste(render(t)[0],(240*i,320*mode))
    save(0,0)
    ui.key(5);ui.key(4)
    save(1,360)
    for k in '5550123':ui.key(11+int(k))
    assert ui.number()==b'5550123'
    save(2,750)
    ui.key(6);assert ui.number()==b'555012'
    for k in range(15):ui.key(11)
    assert len(ui.number())==16
    ui.key(7)
    for i in range(10):
        ui.key(11+i);assert ui.number()==str(i).encode();ui.key(7)
out.save('Preview.png')
for mode in range(2):
    ui.boot(18,42,0,20,12,2026,0)
    if mode:ui.key(9)
    ui.key(5)
    for i,app in enumerate([2,3,4,13,15,14,5,7,0,1,6,16]):
        assert ui.current()==-1-i
        ui.key(5)
        assert ui.current()==app
        render(500*i+200)
        ui.key(7)
        assert ui.current()==-1-i
        ui.key(4)
        render(500*i+400)
    for key,index in [(1,8),(2,0),(3,11),(2,3),(1,11)]:
        ui.key(key)
        assert ui.current()==-1-index
print("Both palettes, 12 shortcuts, Back, wraparound and number entry passed")
faces=Image.new('RGB',(256,160))
for mode in range(2):
    ui.boot(18,42,0,20,12,2026,0)
    if mode:ui.key(9)
    ui.key(5)
    ui.key(5)
    for k in (5,12,13,14,15):
        ui.key(k)
        assert ui.current()==2
    ui.key(7)
    ui.key(2)
    ui.key(5)
    assert ui.current()==15
    def face():
        ui.coverframe(500,buf)
        return Image.frombytes('RGB',(128,160),buf.raw[:128*160*3])
    first=face()
    faces.paste(first,(128*mode,0))
    ui.key(5)
    assert first.tobytes()!=face().tobytes()
    ui.key(7)
    assert ui.current()==-5
faces.resize((512,320),0).save('Cover.png')
print('Cover entry, theme switch, Back and Games checks passed')
