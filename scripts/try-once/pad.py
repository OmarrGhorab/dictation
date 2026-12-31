# For one run only: a window that writes down what mouse and keys do to it.
import sys, time, tkinter as tk
f = open(sys.argv[1], 'a', encoding='utf-8'); r = tk.Tk(); r.title('Pad'); r.state('zoomed')
t = tk.Text(r, font=('Segoe UI', 14), undo=True); t.pack(fill='both', expand=True)
t.insert('1.0', '\n'.join('Line %d of the page' % i for i in range(600))); t.edit_reset()
def say(*a): f.write('%.3f %s\n' % (time.time(), ' '.join(map(str, a)))); f.flush()
last = [0, 0, 0]
def moved(e):
    if time.time() - last[2] > .25: say('moves from', e.x_root, e.y_root)
    last[:] = [e.x_root, e.y_root, time.time()]; r.after(200, lambda x=e.x_root, y=e.y_root: (last[0], last[1]) == (x, y) and time.time() - last[2] > .18 and say('rests at', x, y))
for n, w in ((1, 'left'), (2, 'middle'), (3, 'right')):
    t.bind('<ButtonPress-%d>' % n, lambda e, w=w: say(w, 'down', e.x_root, e.y_root)); t.bind('<ButtonRelease-%d>' % n, lambda e, w=w: say(w, 'up'))
t.bind('<Double-ButtonPress-1>', lambda e: say('left down, double'))
t.bind('<MouseWheel>', lambda e: (say('wheel', e.delta), r.after(60, lambda: say('top line', t.index('@0,0')))))
t.bind('<Shift-MouseWheel>', lambda e: say('wheel across', e.delta))
t.bind('<Motion>', moved); t.bind('<B1-Motion>', moved)
t.bind('<KeyPress>', lambda e: say('key', e.keysym, 'state', hex(e.state)))
r.after(500, lambda: (t.focus_force(), say('ready'))); r.mainloop()
