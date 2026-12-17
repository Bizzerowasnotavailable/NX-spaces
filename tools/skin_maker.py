#!/usr/bin/env python3

"""

NX-spaces Skin Maker

A small orthographic CAD-style editor for .nxskin model.nxmodel files.

Views:

  Front  - looking from +Z, shows X (horizontal) vs Y (vertical)

  Top    - looking from +Y down, shows X (horizontal) vs Z (vertical, inverted)

  Side   - looking from +X, shows Z (horizontal) vs Y (vertical)

Controls:

  Left-click   - select a box / drag to move

  Right-click  - drag to resize

  Wheel        - zoom

  A            - add a new box at origin

  D            - delete selected box

  C            - pick color for selected box

  S            - save model.nxmodel (Ctrl+S)

  O            - open model.nxmodel (Ctrl+O)

  Esc          - deselect

Boxes are clamped to skin bounds: x/z [-0.75, 0.75], y [-0.01, 2.2]

"""

import tkinter as tk

from tkinter import ttk, filedialog, colorchooser, messagebox

import math

# ---------------------------------------------------------------------------

# Skin bounds (match client skin.cpp / tools/nxspaces/src/main.rs)

# ---------------------------------------------------------------------------

SKIN_MIN_X = -0.75

SKIN_MAX_X = 0.75

SKIN_MIN_Z = -0.75

SKIN_MAX_Z = 0.75

SKIN_MIN_Y = -0.01

SKIN_MAX_Y = 2.2

GRID = 0.05  # snap grid in meters

class Box:

    def __init__(self, x=0, y=0, z=0, sx=0.2, sy=0.2, sz=0.2, r=0.5, g=0.5, b=0.5, texture_index=-1):

        self.x = x

        self.y = y

        self.z = z

        self.sx = sx

        self.sy = sy

        self.sz = sz

        self.r = r

        self.g = g

        self.b = b

        self.texture_index = texture_index  # -1 = none, >=0 = texture index for client

        self.selected = False

    def clone(self):

        return Box(self.x, self.y, self.z, self.sx, self.sy, self.sz,

                   self.r, self.g, self.b, self.texture_index)

    def to_line(self):

        base = (f"box {self.x:.3f} {self.y:.3f} {self.z:.3f} "

                f"{self.sx:.3f} {self.sy:.3f} {self.sz:.3f} "

                f"{self.r:.2f} {self.g:.2f} {self.b:.2f}")

        if self.texture_index >= 0:

            base += f" {self.texture_index + 1}"

        return base

    @staticmethod

    def from_line(line):

        parts = line.split()

        if parts[0] != "box" or len(parts) not in (10, 11):

            return None

        try:

            vals = [float(v) for v in parts[1:]]

        except ValueError:

            return None

        tex_index = 0

        if len(vals) >= 10:

            tex_index = int(vals[9])

        texture_index = (tex_index - 1) if tex_index > 0 else -1

        return Box(vals[0], vals[1], vals[2], vals[3], vals[4], vals[5],

                   vals[6], vals[7], vals[8], texture_index)

    def clamp_to_bounds(self):

        """Clamp box position and size to skin bounds."""

        half_x = self.sx * 0.5

        half_y = self.sy * 0.5

        half_z = self.sz * 0.5

        min_x = max(self.x - half_x, SKIN_MIN_X)

        max_x = min(self.x + half_x, SKIN_MAX_X)

        min_y = max(self.y - half_y, SKIN_MIN_Y)

        max_y = min(self.y + half_y, SKIN_MAX_Y)

        min_z = max(self.z - half_z, SKIN_MIN_Z)

        max_z = min(self.z + half_z, SKIN_MAX_Z)

        self.x = (min_x + max_x) * 0.5

        self.y = (min_y + max_y) * 0.5

        self.z = (min_z + max_z) * 0.5

        self.sx = max(0.01, max_x - min_x)

        self.sy = max(0.01, max_y - min_y)

        self.sz = max(0.01, max_z - min_z)

# ---------------------------------------------------------------------------

# View / projection helpers

# ---------------------------------------------------------------------------

class View:

    """An orthographic view configuration."""

    def __init__(self, name, h_axis, v_axis, h_flip=False, v_flip=False):

        self.name = name

        self.h_axis = h_axis   # 'x', 'y', or 'z'

        self.v_axis = v_axis

        self.h_flip = h_flip

        self.v_flip = v_flip

    def get_h(self, box):

        if self.h_axis == 'x':

            v = box.x

        elif self.h_axis == 'y':

            v = box.y

        else:

            v = box.z

        return -v if self.h_flip else v

    def get_v(self, box):

        if self.v_axis == 'x':

            v = box.x

        elif self.v_axis == 'y':

            v = box.y

        else:

            v = box.z

        return -v if self.v_flip else v

    def get_h_half(self, box):

        if self.h_axis == 'x':

            return box.sx * 0.5

        elif self.h_axis == 'y':

            return box.sy * 0.5

        return box.sz * 0.5

    def get_v_half(self, box):

        if self.v_axis == 'x':

            return box.sx * 0.5

        elif self.v_axis == 'y':

            return box.sy * 0.5

        return box.sz * 0.5

# Front: X horizontal, Y vertical

VIEW_FRONT = View("Front", 'x', 'y')

# Top: X horizontal, Z vertical (inverted so +Z is up)

VIEW_TOP = View("Top", 'x', 'z', v_flip=True)

# Side: Z horizontal, Y vertical

VIEW_SIDE = View("Side", 'z', 'y')

# Bottom: X horizontal, Z vertical

VIEW_BOTTOM = View("Bottom", 'x', 'z', h_flip=True, v_flip=True)

# Left: Z horizontal, Y vertical (from -X looking +X)

VIEW_LEFT = View("Left", 'z', 'y', h_flip=True)

# Right: Z horizontal, Y vertical

VIEW_RIGHT = View("Right", 'z', 'y')

ALL_VIEWS = [VIEW_FRONT, VIEW_TOP, VIEW_SIDE, VIEW_BOTTOM, VIEW_LEFT, VIEW_RIGHT]

# ---------------------------------------------------------------------------

# Application

# ---------------------------------------------------------------------------

class SkinMaker:

    def __init__(self, root):

        self.root = root

        self.root.title("NX-spaces Skin Maker")

        self.root.geometry("1200x800")

        self.boxes = []

        self.selected_index = -1

        self.zoom = 1.0         # zoom factor

        self.offset_x = 0.0     # pan offset in meters

        self.offset_y = 0.0

        self._updating_props = False

        # Interaction state

        self.drag_start = None

        self.drag_box_index = -1

        self.drag_mode = None   # 'move', 'resize', or 'pan'

        self._build_ui()

        self._bind_keys()

        self._add_default_boxes()

        self.redraw()

    # ------------------------------------------------------------------

    # UI construction

    # ------------------------------------------------------------------

    def _build_ui(self):

        menubar = tk.Menu(self.root)

        filemenu = tk.Menu(menubar, tearoff=0)

        filemenu.add_command(label="New", command=self.new_file, accelerator="Ctrl+N")

        filemenu.add_command(label="Open", command=self.open_file, accelerator="Ctrl+O")

        filemenu.add_command(label="Save", command=self.save_file, accelerator="Ctrl+S")

        filemenu.add_command(label="Save As", command=self.save_file_as)

        filemenu.add_separator()

        filemenu.add_command(label="Exit", command=self.root.quit)

        menubar.add_cascade(label="File", menu=filemenu)

        editmenu = tk.Menu(menubar, tearoff=0)

        editmenu.add_command(label="Add Box", command=self.add_box, accelerator="A")

        editmenu.add_command(label="Delete Box", command=self.delete_box, accelerator="D")

        editmenu.add_command(label="Pick Color", command=self.pick_color, accelerator="C")

        editmenu.add_separator()

        editmenu.add_command(label="Select None", command=self.deselect, accelerator="Esc")

        menubar.add_cascade(label="Edit", menu=editmenu)

        texmenu = tk.Menu(menubar, tearoff=0)

        texmenu.add_command(label="Open Texture Painter", command=self.open_texture_painter)

        menubar.add_cascade(label="Texture", menu=texmenu)

        self.root.config(menu=menubar)

        paned = ttk.PanedWindow(self.root, orient=tk.HORIZONTAL)

        paned.pack(fill=tk.BOTH, expand=True)

        # Left: views canvas area

        self.view_frame = ttk.Frame(paned)

        paned.add(self.view_frame, weight=3)

        self.canvases = {}

        for i, view in enumerate(ALL_VIEWS):

            row = i // 3

            col = i % 3

            frame = ttk.LabelFrame(self.view_frame, text=view.name)

            frame.grid(row=row, column=col, padx=5, pady=5, sticky="nsew")

            self.view_frame.grid_rowconfigure(row, weight=1)

            self.view_frame.grid_columnconfigure(col, weight=1)

            canvas = tk.Canvas(frame, bg="#1a1a2e", highlightthickness=0)

            canvas.pack(fill=tk.BOTH, expand=True, padx=2, pady=2)

            canvas.bind("<Button-1>", lambda e, v=view: self.on_canvas_press(e, v))

            canvas.bind("<B1-Motion>", lambda e, v=view: self.on_canvas_drag(e, v))

            canvas.bind("<ButtonRelease-1>", lambda e: self.on_canvas_release(e))

            canvas.bind("<Button-3>", lambda e, v=view: self.on_canvas_right_press(e, v))

            canvas.bind("<B3-Motion>", lambda e, v=view: self.on_canvas_right_drag(e, v))

            canvas.bind("<ButtonRelease-3>", lambda e: self.on_canvas_right_release(e))

            canvas.bind("<MouseWheel>", lambda e: self.on_mouse_wheel(e))

            canvas.bind("<Configure>", lambda e: self.redraw())

            self.canvases[view.name] = canvas

        # Right: properties panel

        self.prop_frame = ttk.LabelFrame(paned, text="Properties")

        paned.add(self.prop_frame, weight=1)

        self.prop_selected_label = ttk.Label(self.prop_frame, text="No box selected")

        self.prop_selected_label.pack(anchor=tk.W, padx=8, pady=4)

        self._add_prop_row("X (center)", "prop_x", 0)

        self._add_prop_row("Y (center)", "prop_y", 1)

        self._add_prop_row("Z (center)", "prop_z", 2)

        self._add_prop_row("Size X", "prop_sx", 3)

        self._add_prop_row("Size Y", "prop_sy", 4)

        self._add_prop_row("Size Z", "prop_sz", 5)

        self._add_prop_row("Color R", "prop_r", 6)

        self._add_prop_row("Color G", "prop_g", 7)

        self._add_prop_row("Color B", "prop_b", 8)

        # Texture index: 0 = none, 1..N = texture N-1. Spinbox 0..16.

        self.prop_texture_index = tk.IntVar(value=0)

        self.prop_texture_index.trace_add("write", lambda *_: self.on_prop_change("prop_texture_index"))

        ti_frame = ttk.Frame(self.prop_frame)

        ti_frame.pack(fill=tk.X, padx=8, pady=1)

        ttk.Label(ti_frame, text="Texture", width=8, anchor=tk.W).pack(side=tk.LEFT)

        ttk.Spinbox(ti_frame, from_=0, to=16, textvariable=self.prop_texture_index,

                    width=6).pack(side=tk.LEFT, padx=2)

        btn_frame = ttk.Frame(self.prop_frame)

        btn_frame.pack(fill=tk.X, padx=8, pady=8)

        ttk.Button(btn_frame, text="Pick Color", command=self.pick_color).pack(side=tk.LEFT, padx=2)

        ttk.Button(btn_frame, text="Apply", command=self.apply_props).pack(side=tk.LEFT, padx=2)

        ttk.Button(btn_frame, text="Delete", command=self.delete_box).pack(side=tk.LEFT, padx=2)

        # Bottom status bar

        self.status_var = tk.StringVar(value="Ready")

        status = ttk.Label(self.root, textvariable=self.status_var,

                           relief=tk.SUNKEN, anchor=tk.W)

        status.pack(side=tk.BOTTOM, fill=tk.X)

        # Box list

        list_frame = ttk.LabelFrame(self.root, text="Boxes")

        list_frame.pack(side=tk.BOTTOM, fill=tk.X, padx=5, pady=2)

        self.box_list = tk.Listbox(list_frame, height=4)

        self.box_list.pack(fill=tk.X, padx=5, pady=2)

        self.box_list.bind("<<ListboxSelect>>", self.on_listbox_select)

    def _add_prop_row(self, label, attr, row):

        frame = ttk.Frame(self.prop_frame)

        frame.pack(fill=tk.X, padx=8, pady=1)

        ttk.Label(frame, text=label, width=12).pack(side=tk.LEFT)

        var = tk.DoubleVar(value=0.0)

        var.trace_add("write", lambda *_, a=attr: self.on_prop_change(a))

        entry = ttk.Entry(frame, textvariable=var, width=10)

        entry.pack(side=tk.RIGHT)

        setattr(self, attr, var)

    # ------------------------------------------------------------------

    # File operations

    # ------------------------------------------------------------------

    def new_file(self):

        if self.boxes and not messagebox.askyesno("New", "Discard unsaved changes?"):

            return

        self.boxes = []

        self.selected_index = -1

        self.redraw()

    def open_file(self):

        path = filedialog.askopenfilename(

            title="Open model.nxmodel",

            filetypes=[("NX-spaces model", "*.nxmodel"), ("All files", "*.*")]

        )

        if not path:

            return

        try:

            boxes = []

            with open(path, "r") as f:

                for line in f:

                    line = line.strip()

                    if not line or line.startswith("#"):

                        continue

                    b = Box.from_line(line)

                    if b:

                        boxes.append(b)

            self.boxes = boxes

            self.selected_index = -1

            self.redraw()

            self.status_var.set(f"Opened {path} ({len(boxes)} boxes)")

        except Exception as exc:

            messagebox.showerror("Open failed", str(exc))

    def save_file(self):

        path = filedialog.asksaveasfilename(

            title="Save model.nxmodel",

            defaultextension=".nxmodel",

            filetypes=[("NX-spaces model", "*.nxmodel"), ("All files", "*.*")]

        )

        if not path:

            return

        try:

            with open(path, "w") as f:

                f.write("# NX-spaces player skin model\n")

                f.write("# Origin at feet center, +Y up, facing -Z\n")

                f.write("# Bounds: x/z [-0.75, 0.75], y [-0.01, 2.2]\n")

                for b in self.boxes:

                    f.write(b.to_line() + "\n")

            self.status_var.set(f"Saved {path} ({len(self.boxes)} boxes)")

        except Exception as exc:

            messagebox.showerror("Save failed", str(exc))

    def save_file_as(self):

        self.save_file()

    # ------------------------------------------------------------------

    # Box operations

    # ------------------------------------------------------------------

    def _add_default_boxes(self):

        self.boxes = [

            Box(-0.125, 0.32, 0, 0.25, 0.64, 0.28, 0.18, 0.20, 0.24),

            Box(0.125, 0.32, 0, 0.25, 0.64, 0.28, 0.18, 0.20, 0.24),

            Box(0, 0.92, 0, 0.56, 0.56, 0.28, 0.22, 0.30, 0.50),

            Box(-0.405, 0.92, 0, 0.25, 0.56, 0.28, 0.18, 0.20, 0.24),

            Box(0.405, 0.92, 0, 0.25, 0.56, 0.28, 0.18, 0.20, 0.24),

            Box(0, 1.40, 0, 0.34, 0.30, 0.32, 0.88, 0.70, 0.55),

        ]

        self.selected_index = -1

    def add_box(self):

        b = Box(0, 1.0, 0, 0.2, 0.2, 0.2, 0.6, 0.6, 0.6)

        b.clamp_to_bounds()

        self.boxes.append(b)

        self.selected_index = len(self.boxes) - 1

        self.redraw()

        self.status_var.set(f"Added box {self.selected_index}")

    def delete_box(self):

        if self.selected_index < 0 or self.selected_index >= len(self.boxes):

            return

        del self.boxes[self.selected_index]

        if self.selected_index >= len(self.boxes):

            self.selected_index = len(self.boxes) - 1

        self.redraw()

    def pick_color(self):

        if self.selected_index < 0:

            return

        b = self.boxes[self.selected_index]

        color = colorchooser.askcolor(

            color=f"#{int(b.r*255):02x}{int(b.g*255):02x}{int(b.b*255):02x}",

            title="Pick box color"

        )

        if color[0]:

            b.r = color[0][0] / 255.0

            b.g = color[0][1] / 255.0

            b.b = color[0][2] / 255.0

            self._update_props()

            self.redraw()

    def deselect(self):

        self.selected_index = -1

        self._update_props()

        self.redraw()

    def open_texture_painter(self):
        TexturePainter(self.root, self.boxes, self.equipped_texture_files)

    def equipped_texture_files(self):
        skin_dir = os.path.dirname(self.skin_path) if self.skin_path else None
        if not skin_dir:
            return {}
        files = {}
        for i in range(16):
            name = f"texture_{i}.png"
            p = os.path.join(skin_dir, name)
            if os.path.exists(p):
                files[i] = p
        return files

    # ------------------------------------------------------------------

    # Coordinate conversion

    # ------------------------------------------------------------------

    def _view_bounds(self, view):

        pad = 0.1

        axis_range = {

            'x': (SKIN_MIN_X - pad, SKIN_MAX_X + pad),

            'y': (SKIN_MIN_Y - pad, SKIN_MAX_Y + pad),

            'z': (SKIN_MIN_Z - pad, SKIN_MAX_Z + pad),

        }

        return axis_range[view.h_axis], axis_range[view.v_axis]

    def _world_to_canvas(self, view, canvas_w, canvas_h, h_world, v_world):

        (h_min, h_max), (v_min, v_max) = self._view_bounds(view)

        h_span0 = h_max - h_min

        v_span0 = v_max - v_min

        h_span = h_span0 / self.zoom

        v_span = v_span0 / self.zoom

        h_center = (h_min + h_max) / 2.0 + self.offset_x

        v_center = (v_min + v_max) / 2.0 + self.offset_y

        h_norm = (h_world - (h_center - h_span / 2.0)) / h_span

        v_norm = (v_world - (v_center - v_span / 2.0)) / v_span

        cx = h_norm * canvas_w

        cy = (1.0 - v_norm) * canvas_h  # canvas Y is down

        return cx, cy

    def _canvas_to_world(self, view, canvas_w, canvas_h, cx, cy):

        (h_min, h_max), (v_min, v_max) = self._view_bounds(view)

        h_span = h_max - h_min

        v_span = v_max - v_min

        h_norm = cx / canvas_w

        v_norm = 1.0 - cy / canvas_h

        h_span0 = h_max - h_min

        v_span0 = v_max - v_min

        h_span = h_span0 / self.zoom

        v_span = v_span0 / self.zoom

        h_center = (h_min + h_max) / 2.0 + self.offset_x

        v_center = (v_min + v_max) / 2.0 + self.offset_y

        h_world = (h_center - h_span / 2.0) + h_norm * h_span

        v_world = (v_center - v_span / 2.0) + v_norm * v_span

        return h_world, v_world

    # ------------------------------------------------------------------

    # Drawing

    # ------------------------------------------------------------------

    def redraw(self):

        self._update_box_list()

        self._update_props()

        for view in ALL_VIEWS:

            canvas = self.canvases[view.name]

            canvas.delete("all")

            canvas_w = canvas.winfo_width()

            canvas_h = canvas.winfo_height()

            if canvas_w < 10 or canvas_h < 10:

                continue

            # Draw center crosshair

            cx0, cy0 = self._world_to_canvas(view, canvas_w, canvas_h, 0, 0)

            canvas.create_line(cx0 - 10, cy0, cx0 + 10, cy0, fill="#333344", width=1)

            canvas.create_line(cx0, cy0 - 10, cx0, cy0 + 10, fill="#333344", width=1)

            # Draw grid

            self._draw_grid(view, canvas_w, canvas_h)

            # Draw bounds rectangle

            self._draw_bounds(view, canvas_w, canvas_h)

            # Draw boxes

            for i, box in enumerate(self.boxes):

                self._draw_box_in_view(canvas, view, canvas_w, canvas_h, box, i)

    def _draw_grid(self, view, canvas_w, canvas_h):

        (h_min, h_max), (v_min, v_max) = self._view_bounds(view)

        step = GRID

        v = math.floor(v_min / step) * step

        while v <= v_max:

            _, cy = self._world_to_canvas(view, canvas_w, canvas_h, 0, v)

            color = "#2a2a3a" if abs(v) < 1e-6 else "#1f1f2e"

            canvas = self.canvases[view.name]

            canvas.create_line(0, cy, canvas_w, cy, fill=color, width=1)

            v += step

        h = math.floor(h_min / step) * step

        while h <= h_max:

            cx, _ = self._world_to_canvas(view, canvas_w, canvas_h, h, 0)

            color = "#2a2a3a" if abs(h) < 1e-6 else "#1f1f2e"

            canvas = self.canvases[view.name]

            canvas.create_line(cx, 0, cx, canvas_h, fill=color, width=1)

            h += step

    def _draw_bounds(self, view, canvas_w, canvas_h):

        bounds = {

            'x': (SKIN_MIN_X, SKIN_MAX_X),

            'y': (SKIN_MIN_Y, SKIN_MAX_Y),

            'z': (SKIN_MIN_Z, SKIN_MAX_Z),

        }

        h_lo, h_hi = bounds[view.h_axis]

        v_lo, v_hi = bounds[view.v_axis]

        c1 = self._world_to_canvas(view, canvas_w, canvas_h, h_lo, v_lo)

        c2 = self._world_to_canvas(view, canvas_w, canvas_h, h_hi, v_hi)

        canvas = self.canvases[view.name]

        canvas.create_rectangle(c1[0], c1[1], c2[0], c2[1],

                                outline="#4a4a6a", width=1, dash=(4, 4))

    def _draw_box_in_view(self, canvas, view, canvas_w, canvas_h, box, index):

        h_c = view.get_h(box)

        v_c = view.get_v(box)

        h_h = view.get_h_half(box)

        v_h = view.get_v_half(box)

        c_cx, c_cy = self._world_to_canvas(view, canvas_w, canvas_h, h_c, v_c)

        # Convert half-extents to pixels

        (h_min, h_max), (v_min, v_max) = self._view_bounds(view)

        h_span = h_max - h_min

        v_span = v_max - v_min

        hh_px = h_h / h_span * canvas_w

        vv_px = v_h / v_span * canvas_h

        x1 = c_cx - hh_px

        y1 = c_cy - vv_px

        x2 = c_cx + hh_px

        y2 = c_cy + vv_px

        color = f"#{int(box.r*255):02x}{int(box.g*255):02x}{int(box.b*255):02x}"

        if index == self.selected_index:

            outline = "#ffff00"

            width = 3

        else:

            outline = "#ffffff"

            width = 1

        canvas.create_rectangle(x1, y1, x2, y2, fill=color, outline=outline, width=width)

        canvas.create_oval(c_cx - 2, c_cy - 2, c_cx + 2, c_cy + 2, fill=outline, outline="")

    # ------------------------------------------------------------------

    # Interaction

    # ------------------------------------------------------------------

    def _find_box_at(self, view, canvas_w, canvas_h, cx, cy):

        h_world, v_world = self._canvas_to_world(view, canvas_w, canvas_h, cx, cy)

        for i in range(len(self.boxes) - 1, -1, -1):

            box = self.boxes[i]

            h_c = view.get_h(box)

            v_c = view.get_v(box)

            h_h = view.get_h_half(box)

            v_h = view.get_v_half(box)

            if abs(h_world - h_c) <= h_h and abs(v_world - v_c) <= v_h:

                return i

        return -1

    def on_canvas_press(self, event, view):

        canvas = event.widget

        canvas_w = canvas.winfo_width()

        canvas_h = canvas.winfo_height()

        idx = self._find_box_at(view, canvas_w, canvas_h, event.x, event.y)

        if idx >= 0:

            self.selected_index = idx

            self.drag_box_index = idx

            self.drag_mode = 'move'

            self.drag_start = (event.x, event.y)

            self._update_props()

            self.redraw()

        else:

            self.deselect()

            self.drag_start = (event.x, event.y)

            self.drag_mode = 'pan'

    def on_canvas_drag(self, event, view):

        canvas = event.widget

        if self.drag_mode == 'move' and self.drag_box_index >= 0:

            canvas = event.widget

            canvas_w = canvas.winfo_width()

            canvas_h = canvas.winfo_height()

            (h_min, h_max), (v_min, v_max) = self._view_bounds(view)

            h_span0 = h_max - h_min

            v_span0 = v_max - v_min

            scale_h = canvas_w * self.zoom / h_span0 if h_span0 else 1.0

            scale_v = canvas_h * self.zoom / v_span0 if v_span0 else 1.0

            dx = (event.x - self.drag_start[0]) / scale_h

            dy = (event.y - self.drag_start[1]) / scale_v

            box = self.boxes[self.drag_box_index]

            if view.h_axis == 'x':

                box.x += dx

            elif view.h_axis == 'y':

                box.y += dx

            else:

                box.z += dx

            if view.v_axis == 'x':

                box.x -= dy

            elif view.v_axis == 'y':

                box.y -= dy

            else:

                box.z -= dy

            box.clamp_to_bounds()

            self.drag_start = (event.x, event.y)

            self.redraw()

        elif self.drag_mode == 'pan':

            canvas = event.widget

            canvas_w = canvas.winfo_width()

            canvas_h = canvas.winfo_height()

            (h_min, h_max), (v_min, v_max) = self._view_bounds(view)

            h_span0 = h_max - h_min

            v_span0 = v_max - v_min

            scale_h = canvas_w * self.zoom / h_span0 if h_span0 else 1.0

            scale_v = canvas_h * self.zoom / v_span0 if v_span0 else 1.0

            dx = (event.x - self.drag_start[0]) / scale_h

            dy = (event.y - self.drag_start[1]) / scale_v

            self.offset_x -= dx

            self.offset_y += dy

            self.drag_start = (event.x, event.y)

            self.redraw()

    def on_canvas_release(self, event):

        self.drag_mode = None

        self.drag_box_index = -1

    def on_canvas_right_press(self, event, view):

        canvas = event.widget

        canvas_w = canvas.winfo_width()

        canvas_h = canvas.winfo_height()

        idx = self._find_box_at(view, canvas_w, canvas_h, event.x, event.y)

        if idx >= 0:

            self.selected_index = idx

            self.drag_box_index = idx

            self.drag_mode = 'resize'

            self.drag_start = (event.x, event.y)

            self._update_props()

            self.redraw()

    def on_canvas_right_drag(self, event, view):

        if self.drag_mode != 'resize' or self.drag_box_index < 0:

            return

        box = self.boxes[self.drag_box_index]

        canvas = event.widget if hasattr(event, 'widget') else None

        if canvas is None:

            canvas = list(self.canvases.values())[0]

        canvas_w = canvas.winfo_width()

        canvas_h = canvas.winfo_height()

        (h_min, h_max), (v_min, v_max) = self._view_bounds(view)

        h_span0 = h_max - h_min

        v_span0 = v_max - v_min

        scale_h = canvas_w * self.zoom / h_span0 if h_span0 else 1.0

        scale_v = canvas_h * self.zoom / v_span0 if v_span0 else 1.0

        dx = (event.x - self.drag_start[0]) / scale_h

        dy = (event.y - self.drag_start[1]) / scale_v

        box.sx = max(0.01, box.sx + dx * 2)

        box.sy = max(0.01, box.sy + dy * 2)

        box.sz = max(0.01, box.sz + dx * 2)

        box.clamp_to_bounds()

        self.drag_start = (event.x, event.y)

        self.redraw()

    def on_canvas_right_release(self, event):

        self.drag_mode = None

        self.drag_box_index = -1

    def on_mouse_wheel(self, event):

        factor = 1.1 if event.delta > 0 else 0.9

        canvas = event.widget

        canvas_w = canvas.winfo_width()

        canvas_h = canvas.winfo_height()

        view = None

        for v in ALL_VIEWS:

            if self.canvases.get(v.name) is canvas:

                view = v

                break

        if view is None:

            view = ALL_VIEWS[0]

        h_w, v_w = self._canvas_to_world(view, canvas_w, canvas_h, event.x, event.y)

        self.zoom *= factor

        self.zoom = max(0.2, min(10.0, self.zoom))

        h_w2, v_w2 = self._canvas_to_world(view, canvas_w, canvas_h, event.x, event.y)

        self.offset_x += h_w - h_w2

        self.offset_y += v_w - v_w2

        self.redraw()

    # ------------------------------------------------------------------

    # Properties panel

    # ------------------------------------------------------------------

    def _update_props(self):

        self._updating_props = True

        try:

            if self.selected_index < 0 or self.selected_index >= len(self.boxes):

                self.prop_selected_label.config(text="No box selected")

                for attr in ["prop_x", "prop_y", "prop_z", "prop_sx", "prop_sy",

                             "prop_sz", "prop_r", "prop_g", "prop_b"]:

                    getattr(self, attr).set(0.0)

                self.prop_texture_index.set(0)

                return

            b = self.boxes[self.selected_index]

            self.prop_selected_label.config(text=f"Box {self.selected_index}")

            self.prop_x.set(b.x)

            self.prop_y.set(b.y)

            self.prop_z.set(b.z)

            self.prop_sx.set(b.sx)

            self.prop_sy.set(b.sy)

            self.prop_sz.set(b.sz)

            self.prop_r.set(b.r)

            self.prop_g.set(b.g)

            self.prop_b.set(b.b)

            self.prop_texture_index.set(b.texture_index + 1)

        finally:

            self._updating_props = False

    def on_prop_change(self, attr):

        if self._updating_props:

            return

        if self.selected_index < 0:

            return

        b = self.boxes[self.selected_index]

        try:

            if attr == "prop_x":

                b.x = self.prop_x.get()

            elif attr == "prop_y":

                b.y = self.prop_y.get()

            elif attr == "prop_z":

                b.z = self.prop_z.get()

            elif attr == "prop_sx":

                b.sx = max(0.01, self.prop_sx.get())

            elif attr == "prop_sy":

                b.sy = max(0.01, self.prop_sy.get())

            elif attr == "prop_sz":

                b.sz = max(0.01, self.prop_sz.get())

            elif attr == "prop_r":

                b.r = max(0.0, min(1.0, self.prop_r.get()))

            elif attr == "prop_g":

                b.g = max(0.0, min(1.0, self.prop_g.get()))

            elif attr == "prop_b":

                b.b = max(0.0, min(1.0, self.prop_b.get()))

            elif attr == "prop_texture_index":

                b.texture_index = max(0, self.prop_texture_index.get()) - 1

            b.clamp_to_bounds()

            self.redraw()

        except tk.TclError:

            pass

    def apply_props(self):

        for attr in ["prop_x", "prop_y", "prop_z", "prop_sx", "prop_sy",

                     "prop_sz", "prop_r", "prop_g", "prop_b"]:

            self.on_prop_change(attr)

        self.redraw()

    # ------------------------------------------------------------------

    # Box list

    # ------------------------------------------------------------------

    def _update_box_list(self):

        self.box_list.delete(0, tk.END)

        for i, b in enumerate(self.boxes):

            label = f"[{i}] {b.to_line()}"

            self.box_list.insert(tk.END, label)

            if i == self.selected_index:

                self.box_list.selection_set(i)

                self.box_list.see(i)

    def on_listbox_select(self, event):

        sel = self.box_list.curselection()

        if sel:

            self.selected_index = sel[0]

            self._update_props()

            self.redraw()

    # ------------------------------------------------------------------

    # Key bindings

    # ------------------------------------------------------------------

    def _bind_keys(self):

        self.root.bind("<Key>", self.on_key)

        self.root.focus_set()

    def on_key(self, event):

        if isinstance(event.widget, (tk.Entry, ttk.Entry)) and not (event.state & 0x4):

            return

        key = event.keysym.lower()

        if key == 'a':

            self.add_box()

        elif key == 'd':

            self.delete_box()

        elif key == 'c':

            self.pick_color()

        elif key == 's':

            if event.state & 0x4:  # Ctrl

                self.save_file()

        elif key == 'o':

            if event.state & 0x4:  # Ctrl

                self.open_file()

        elif key == 'escape':

            self.deselect()

        elif key == 'n':

            if event.state & 0x4:

                self.new_file()

class TexturePainter:

    """A simple pixel painter for skin textures (texture_0.png, texture_1.png, ...).
    Paints into the box's current texture file (texture_<box_index>.png) when Save is used."""

    def __init__(self, parent, boxes=None, texture_files=None):
        self.boxes = boxes if boxes is not None else []
        self.texture_files = texture_files if texture_files else {}
        self.win = tk.Toplevel(parent)

        self.win.title("NX-spaces Texture Painter")

        self.win.geometry("760x820")

        self.boxes = boxes if boxes is not None else []

        self.tex_w = 64

        self.tex_h = 64

        self.scale = 8

        self.image = None

        self.photo = None

        self.preview_photo = None

        self.tool = "brush"   # brush / eraser

        self.brush_size = 1

        self.color = (0, 0, 0, 255)

        self._dragging = False

        # Top toolbar

        bar = ttk.Frame(self.win)

        bar.pack(fill=tk.X, padx=4, pady=4)

        ttk.Button(bar, text="New", command=self.new_texture).pack(side=tk.LEFT, padx=2)

        ttk.Button(bar, text="Open", command=self.open_texture).pack(side=tk.LEFT, padx=2)

        ttk.Button(bar, text="Save", command=self.save_texture).pack(side=tk.LEFT, padx=2)

        ttk.Separator(bar, orient=tk.VERTICAL).pack(side=tk.LEFT, fill=tk.Y, padx=4)

        ttk.Button(bar, text="Brush", command=lambda: self.set_tool("brush")).pack(side=tk.LEFT, padx=2)

        ttk.Button(bar, text="Eraser", command=lambda: self.set_tool("eraser")).pack(side=tk.LEFT, padx=2)

        ttk.Button(bar, text="Color", command=self.pick_color).pack(side=tk.LEFT, padx=2)

        ttk.Label(bar, text="Size").pack(side=tk.LEFT, padx=2)

        self.size_var = tk.IntVar(value=1)

        ttk.Spinbox(bar, from_=1, to=16, textvariable=self.size_var, width=4).pack(side=tk.LEFT)

        ttk.Button(bar, text="Clear", command=self.clear).pack(side=tk.LEFT, padx=2)

        # Canvas

        self.canvas = tk.Canvas(self.win, width=self.tex_w * self.scale,

                                height=self.tex_h * self.scale,

                                bg="#222222", highlightthickness=0)

        self.canvas.pack(padx=4, pady=4)

        self.canvas.bind("<Button-1>", self.on_press)

        self.canvas.bind("<B1-Motion>", self.on_drag)

        self.canvas.bind("<ButtonRelease-1>", self.on_release)

        self.status = ttk.Label(self.win, text="New 64x64 texture")

        self.status.pack(side=tk.BOTTOM, fill=tk.X)

        # Live model preview (front view) showing where the texture is applied.

        ttk.Label(self.win, text="Model preview (front view)").pack(anchor=tk.W, padx=4)

        self.preview_label = ttk.Label(self.win)

        self.preview_label.pack(padx=4, pady=4)

        self.new_texture()

    def new_texture(self):

        from PIL import Image

        self.tex_w = 64

        self.tex_h = 64

        self.image = Image.new("RGBA", (self.tex_w, self.tex_h), (0, 0, 0, 0))

        self.scale = 8

        self.canvas.config(width=self.tex_w * self.scale, height=self.tex_h * self.scale)

        self.refresh()

        self.status.config(text="New 64x64 texture")

    def open_texture(self):

        from PIL import Image

        path = filedialog.askopenfilename(

            title="Open texture.png",

            filetypes=[("PNG image", "*.png"), ("All files", "*.*")]

        )

        if not path:

            return

        try:

            img = Image.open(path).convert("RGBA")

            self.image = img

            self.tex_w, self.tex_h = img.size

            self.scale = max(1, 512 // max(self.tex_w, self.tex_h))

            self.canvas.config(width=self.tex_w * self.scale,

                              height=self.tex_h * self.scale)

            self.refresh()

            self.status.config(text=f"Opened {path} ({self.tex_w}x{self.tex_h})")

        except Exception as exc:

            messagebox.showerror("Open failed", str(exc))

    def save_texture(self):

        path = filedialog.asksaveasfilename(

            title="Save texture.png",

            defaultextension=".png",

            filetypes=[("PNG image", "*.png"), ("All files", "*.*")]

        )

        if not path:

            return

        try:

            self.image.save(path)

            self.status.config(text=f"Saved {path}")

        except Exception as exc:

            messagebox.showerror("Save failed", str(exc))

    def set_tool(self, tool):

        self.tool = tool

        self.status.config(text=f"Tool: {tool}")

    def pick_color(self):

        c = colorchooser.askcolor(title="Pick brush color")

        if c[0]:

            self.color = (int(c[0][0]), int(c[0][1]), int(c[0][2]), 255)

    def clear(self):

        from PIL import Image

        self.image = Image.new("RGBA", (self.tex_w, self.tex_h), (0, 0, 0, 0))

        self.refresh()

    def _canvas_to_pixel(self, x, y):

        px = x // self.scale

        py = y // self.scale

        px = max(0, min(self.tex_w - 1, px))

        py = max(0, min(self.tex_h - 1, py))

        return px, py

    def paint_at(self, x, y):

        from PIL import ImageDraw

        px, py = self._canvas_to_pixel(x, y)

        bs = max(1, self.size_var.get())

        draw = ImageDraw.Draw(self.image)

        col = (0, 0, 0, 0) if self.tool == "eraser" else self.color

        if bs <= 1:

            draw.point((px, py), fill=col)

        else:

            r = bs // 2

            draw.ellipse((px - r, py - r, px + r, py + r), fill=col)

        self.refresh()

    def on_press(self, event):

        self._dragging = True

        self.paint_at(event.x, event.y)

    def on_drag(self, event):

        if self._dragging:

            self.paint_at(event.x, event.y)

    def on_release(self, event):

        self._dragging = False

    def refresh(self):

        from PIL import Image, ImageTk

        self.photo = ImageTk.PhotoImage(self.image.resize(

            (self.tex_w * self.scale, self.tex_h * self.scale), Image.NEAREST))

        self.canvas.delete("all")

        self.canvas.create_image(0, 0, anchor=tk.NW, image=self.photo)

        self.render_preview()

    def render_preview(self):

        from PIL import Image, ImageDraw, ImageTk

        W, H = 256, 256

        img = Image.new("RGBA", (W, H), (40, 40, 50, 255))

        draw = ImageDraw.Draw(img)

        # Bounds for front view: x in [-0.75,0.75], y in [-0.01,2.2]

        xmin, xmax = -0.75, 0.75

        ymin, ymax = -0.01, 2.2

        def to_px(x, y):

            px = int((x - xmin) / (xmax - xmin) * (W - 1))

            py = int((ymax - y) / (ymax - ymin) * (H - 1))

            return px, py

        # Draw boxes back-to-front by z (approx: draw all, textured ones with texture)

        for b in self.boxes:

            x0 = b.x - b.sx / 2.0

            x1 = b.x + b.sx / 2.0

            y0 = b.y - b.sy / 2.0

            y1 = b.y + b.sy / 2.0

            p0 = to_px(x0, y0)

            p1 = to_px(x1, y1)

            left, right = sorted((p0[0], p1[0]))

            top, bottom = sorted((p0[1], p1[1]))

            if b.texture_index >= 0 and self.image is not None:

                # Paste the texture scaled to the box rect.

                tw = max(1, right - left + 1)

                th = max(1, bottom - top + 1)

                patch = self.image.resize((tw, th), Image.NEAREST)

                img.paste(patch, (left, top), patch)

            else:

                col = (int(b.r * 255), int(b.g * 255), int(b.b * 255), 255)

                draw.rectangle((left, top, right, bottom), fill=col, outline=(200, 200, 200, 255))

        self.preview_photo = ImageTk.PhotoImage(img)

        self.preview_label.config(image=self.preview_photo)

def main():

    root = tk.Tk()

    app = SkinMaker(root)

    root.mainloop()

if __name__ == "__main__":

    main()

