import sys

a = open(sys.argv[1]).read()
w = open(sys.argv[2], "w")
b = open(sys.argv[3], "wb")

a = a.replace('{', '[')
a = a.replace('}', ']')
pmode, colorset, width, height, size, payload = eval(a)

print("{%d, %d, %d, %d, %d}" % (pmode, colorset, width, height, size), file=w)

while True:
    c = payload.pop(0)
    if c == 0:
        break
    elif c < 128:
        for _ in range(c):
            x = payload.pop(0).to_bytes(1)
            b.write(x)
    else:
        x = payload.pop(0).to_bytes(1)
        for _ in range(c-128):
            b.write(x)

w.flush()
b.flush()
