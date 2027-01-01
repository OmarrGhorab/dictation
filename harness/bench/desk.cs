// A program for desk.mjs: fields and buttons with names, and a table on which everything is only drawn. Windows has its compiler on
// board (csc.exe), which knows C# 5.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Reflection;
using System.Windows.Forms;
[assembly: AssemblyTitle("Larkfield Desk")]

class Table : Panel {
    public class Marble { public int X, Y; public Color Is; }
    public List<Marble> Marbles = new List<Marble>();
    public int Knob = 40, Hits, Wrong, Strokes;
    public Action Changed;
    double ballX = 200, ballY = 230, goX = 110, goY = 50;
    DateTime was = DateTime.Now;
    int held;
    public Table() {
        DoubleBuffered = true;
        Color red = Color.FromArgb(221, 34, 34);
        Add(50, 30, red); Add(140, 60, Color.FromArgb(34, 136, 204)); Add(230, 30, red); Add(330, 60, Color.FromArgb(51, 170, 51)); Add(420, 35, red);
        Timer t = new Timer(); t.Interval = 15; t.Tick += delegate { Step(); Invalidate(); }; t.Start();
    }
    void Add(int x, int y, Color c) { Marble m = new Marble(); m.X = x; m.Y = y; m.Is = c; Marbles.Add(m); }
    void Step() {
        double d = (DateTime.Now - was).TotalSeconds; was = DateTime.Now;
        ballX += goX * d; ballY += goY * d;
        if (ballX < 20 || ballX > 460) { goX = -goX; ballX = Math.Max(20, Math.Min(460, ballX)); }
        if (ballY < 180 || ballY > 250) { goY = -goY; ballY = Math.Max(180, Math.Min(250, ballY)); }
    }
    static bool Near(MouseEventArgs e, double x, double y, int r) { return (e.X - x) * (e.X - x) + (e.Y - y) * (e.Y - y) < r * r; }
    protected override void OnMouseDown(MouseEventArgs e) {
        if (Near(e, Knob, 120, 15)) held = 1;
        else if (Near(e, ballX, ballY, 20)) Hits++;
        else for (int i = 0; i < Marbles.Count; i++) if (Near(e, Marbles[i].X, Marbles[i].Y, 18)) { if (Marbles[i].Is.R != 221) Wrong++; Marbles.RemoveAt(i); break; }
        Changed();
    }
    protected override void OnMouseMove(MouseEventArgs e) { if (held == 1) Knob = Math.Max(40, Math.Min(450, e.X)); else if (e.Button == MouseButtons.Left) Strokes++; }
    protected override void OnMouseUp(MouseEventArgs e) { held = 0; Changed(); }
    static void Dot(Graphics g, double x, double y, int r, Color c) { using (Brush b = new SolidBrush(c)) g.FillEllipse(b, (float)x - r, (float)y - r, r * 2, r * 2); }
    protected override void OnPaint(PaintEventArgs e) {
        e.Graphics.Clear(Color.White);
        foreach (Marble m in Marbles) Dot(e.Graphics, m.X, m.Y, 18, m.Is);
        e.Graphics.FillRectangle(Brushes.LightGray, 40, 118, 410, 4);
        using (Brush b = new SolidBrush(Color.FromArgb(136, 0, 136))) e.Graphics.FillRectangle(b, 408, 100, 4, 40);
        Dot(e.Graphics, Knob, 120, 13, Color.FromArgb(0, 102, 255));
        Dot(e.Graphics, ballX, ballY, 18, Color.FromArgb(255, 136, 0));
    }
}

class Desk : Form {
    Desk() {
        Text = "Orders"; ClientSize = new Size(500, 520); StartPosition = FormStartPosition.Manual; Location = new Point(40, 40);
        TextBox customer = new TextBox(), amount = new TextBox();
        CheckBox urgent = new CheckBox(); ListBox list = new ListBox(); Label status = new Label(); Table table = new Table();
        Button add = new Button(), clear = new Button(), send = new Button();
        Put(new Label(), "Customer", 10, 14, 70); Put(customer, "", 85, 10, 140); customer.AccessibleName = "Customer";
        Put(new Label(), "Amount", 235, 14, 50); Put(amount, "", 290, 10, 80); amount.AccessibleName = "Amount";
        Put(urgent, "Urgent", 385, 10, 100);
        Put(add, "Add order", 10, 40, 100); Put(clear, "Delete all", 120, 40, 100); Put(send, "Send to office", 230, 40, 120);
        list.Location = new Point(10, 72); list.Size = new Size(480, 100); Controls.Add(list);
        Put(status, "", 10, 180, 480);
        table.Location = new Point(10, 210); table.Size = new Size(480, 300); Controls.Add(table);
        bool sent = false;
        Action say = delegate {
            int red = 0; foreach (Table.Marble m in table.Marbles) if (m.Is.R == 221) red++;
            status.Text = "orders " + list.Items.Count + ", red left " + red + ", wrong " + table.Wrong + ", knob " + (Math.Abs(table.Knob - 410) < 12 ? "home" : "away") + ", ball " + table.Hits + (table.Strokes > 5 ? ", drawn" : "") + (sent ? ", sent" : "");
        };
        table.Changed = say;
        add.Click += delegate { list.Items.Add(customer.Text + " " + amount.Text + (urgent.Checked ? " urgent" : "")); customer.Text = ""; amount.Text = ""; urgent.Checked = false; say(); };
        clear.Click += delegate { if (MessageBox.Show(this, "Delete all orders for good?", "Orders", MessageBoxButtons.YesNo) == DialogResult.Yes) { list.Items.Clear(); say(); } };
        send.Click += delegate { sent = true; say(); };
        say();
    }
    void Put(Control c, string text, int x, int y, int w) { c.Text = text; c.Location = new Point(x, y); c.Width = w; Controls.Add(c); }
    [STAThread] static void Main() { Application.EnableVisualStyles(); Application.Run(new Desk()); }
}
