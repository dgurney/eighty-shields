"""gdb pretty-printers for the typed views of hand-written code
(civ3/include/civ3/guest/view.h): a proxy prints the guest memory it refers to,
and a view the fields of its layout there.

    (gdb) source tools/gdb/civ3_views.py
    (gdb) p map
    $1 = civ3::Map at 0x009e9b6c = {vtable = 6869456, tile_count = 12800,
      tiles = (civ3::Tile **) 0x201a70d8, height = 160, width = 160, wrap_flags = 5}

Each proxy and view holds `mem` (the host address of guest memory) and
`addr` (the guest address). The printer casts mem + addr to the layout type
the proxy stands for and prints that: a view prints as its Layout struct,
without padding, whose gaddr<V> fields print as pointers. By hand the same
is `p *(civ3::MapLayout *)(map.mem + map.addr)`. The accessors are inline,
so gdb can rarely call them (`p map.width()`); print the view, or a proxy
the code holds. Floats print as stored in guest memory, not as the x87
model's values (which differ only in the sign of a NaN, on ARM64).
"""

from __future__ import annotations

import re

import gdb

_PROXY = re.compile(r"^civ3::(Field|Ptr|Array|Text|gaddr|embed)<")
# The layouts' names, by the headers' convention.
_LAYOUT = re.compile(r"^civ3::(\w+::)*\w+Layout(<.*>)?$")


def _fields(val: gdb.Value):
    """A layout's fields, without its padding and static members."""
    for f in val.type.strip_typedefs().fields():
        if hasattr(f, "bitpos") and not f.name.startswith("pad"):
            yield f.name, val[f.name]


def _view_base(t: gdb.Type) -> gdb.Type | None:
    """civ3::View<Derived, Layout>, if t is a view."""
    if t.code != gdb.TYPE_CODE_STRUCT:
        return None
    for f in t.fields():
        if f.is_base_class:
            base = f.type.strip_typedefs()
            if (base.name or "").startswith("civ3::View<"):
                return base
    return None


def _kind(t: gdb.Type) -> str | None:
    m = _PROXY.match(t.name or "")
    return m.group(1) if m else None


def layout_type(t: gdb.Type) -> gdb.Type:
    """The type, as a layout declares it, of what the proxy or view type t
    refers to in guest memory."""
    t = t.strip_typedefs().unqualified()
    kind = _kind(t)
    if kind == "Field":
        return t.template_argument(0)
    if kind == "Ptr":
        return gdb.lookup_type("uint32_t")
    if kind == "Text":
        return gdb.lookup_type("char").array(int(t.template_argument(0)) - 1)
    if kind == "Array":
        return layout_type(t.template_argument(0)).array(int(t.template_argument(1)) - 1)
    base = _view_base(t)
    if base is None:
        raise gdb.GdbError(f"{t} is not a view or a proxy")
    return base.template_argument(1)


def _target(val: gdb.Value) -> gdb.Value:
    host = int(val["mem"]) + int(val["addr"])
    return gdb.Value(host).cast(layout_type(val.type).pointer()).dereference()


def _pointer_to(name: str) -> str:
    return name + ("*" if name.endswith("*") else " *")


def _pointee_name(t: gdb.Type) -> str:
    """What the Ptr or gaddr t points to, a pointer as `V *`."""
    v = t.template_argument(0).strip_typedefs()
    if _kind(v) in ("Ptr", "gaddr"):
        return _pointer_to(_pointee_name(v))
    if _kind(v) == "Field":
        return str(v.template_argument(0))
    return str(v)


class _Proxy:
    def __init__(self, val: gdb.Value):
        self.val = val


class FieldPrinter(_Proxy):
    def to_string(self):
        return _target(self.val)


class TextPrinter(_Proxy):
    def to_string(self):
        raw = bytes(int(b) & 0xFF for b in (_target(self.val)[i] for i in range(int(self.val.type.strip_typedefs()
                                                                                    .template_argument(0)))))
        text = raw.split(b"\0", 1)[0]
        return '"' + text.decode("cp1252", "replace") + '"' + ("" if b"\0" in raw else " (no NUL)")


class PtrPrinter(_Proxy):
    def to_string(self):
        return f"({_pointer_to(_pointee_name(self.val.type.strip_typedefs()))}) 0x{int(_target(self.val)):08x}"


class GaddrPrinter(_Proxy):
    def to_string(self):
        return f"({_pointer_to(_pointee_name(self.val.type.strip_typedefs()))}) 0x{int(self.val['address']) & 0xFFFFFFFF:08x}"


class EmbedPrinter(_Proxy):
    def to_string(self):
        return None

    def children(self):
        return _fields(self.val["value"])


class LayoutPrinter(_Proxy):
    def to_string(self):
        return None

    def children(self):
        return _fields(self.val)


class AggregatePrinter(_Proxy):
    """An Array, or a view: its address, and the layout's fields or
    elements as children (padding left out)."""

    def to_string(self):
        t = self.val.type.strip_typedefs().unqualified()
        return f"{t.name} at 0x{int(self.val['addr']) & 0xFFFFFFFF:08x}"

    def children(self):
        target = _target(self.val)
        t = target.type.strip_typedefs()
        if t.code == gdb.TYPE_CODE_ARRAY:
            elem = self.val.type.strip_typedefs().unqualified().template_argument(0).strip_typedefs()
            lo, hi = t.range()
            for i in range(lo, hi + 1):
                if _kind(elem) == "Ptr":
                    yield f"[{i}]", f"({_pointer_to(_pointee_name(elem))}) 0x{int(target[i]) & 0xFFFFFFFF:08x}"
                else:
                    yield f"[{i}]", target[i]
            return
        yield from _fields(target)

    def display_hint(self):
        return "array" if _kind(self.val.type.strip_typedefs().unqualified()) == "Array" else None


_PRINTERS = {"Field": FieldPrinter, "Text": TextPrinter, "Ptr": PtrPrinter, "gaddr": GaddrPrinter,
             "embed": EmbedPrinter, "Array": AggregatePrinter}


def lookup(val: gdb.Value):
    t = val.type.strip_typedefs().unqualified()
    if t.code == gdb.TYPE_CODE_REF or t.code == gdb.TYPE_CODE_PTR:
        return None
    kind = _kind(t)
    if kind:
        return _PRINTERS[kind](val)
    if _view_base(t) is not None:
        return AggregatePrinter(val)
    if t.code == gdb.TYPE_CODE_STRUCT and _LAYOUT.match(t.name or ""):
        return LayoutPrinter(val)
    return None


gdb.pretty_printers = [p for p in gdb.pretty_printers if getattr(p, "__name__", "") != "civ3_views"]
lookup.__name__ = "civ3_views"
gdb.pretty_printers.append(lookup)
