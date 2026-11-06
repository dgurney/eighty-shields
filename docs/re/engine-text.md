# Engine text parameters and snippets

The engine's script parameter setters are `0x0061c570` (20 integers),
`0x0061c5a0` (ten strings with gender and plural), `0x0061c620` (ten
links), and `0x0061c690` (ten list controls). `0x0061bb80` snapshots the
parameter arrays and `0x0061bc10` restores them. The saved integer array
overlaps the start of the saved link array: saving links overwrites saved
integer slots ten through nineteen, and restore reads those bytes back as
integers. Copy order and the overlap are preserved. The linked-list control
array is not part of that snapshot. Negative string gender/plural arguments
select the defaults, rather than being stored as negative values.

`process_text_snippet` (`0x0061bca0`) expands the engine's `$` tokens. Plain
string references find their first decimal digit; `$$` escapes a dollar.
`$NUMBER`, `$NUM`, and `$HEX` all produce decimal output: the original passes
radix ten even for `$HEX`. `$NUM` also accepts letters A through J for
integer slots ten through nineteen. The long numeric forms subtract ASCII
zero from a single character, so their upper slots are punctuation and
letters through C. The function advances its first stack argument while
parsing; recompiled callers can still observe that write.

`$LINKn` emits `$LINK<name=id>`. A literal `$LINK<...>` is retained and the
scan resumes after its dollar. The two dropdown forms retain their token,
append the selected row's text, and append a tilde. The tilde overwrites the
low byte of the prefix-length local that is then used as a string, so a
prefix of 256 or more characters can add the upper length bytes after the
tilde. The rewrite preserves that behavior.

`$<selector:alternatives>` chooses according to gender and/or plural.
Selectors M/F/N set gender directly, digit selectors fetch the string's
gender and plural fields, and # followed by a digit selects singular only
when that integer equals one. One colon selects plural, two select gender,
three select masculine/nonmasculine crossed with plural, and five select
all three genders crossed with plural. With no inline colons, the first
digit selects a string parameter containing the alternatives. French
language mode elides de/le/la before vowels, h, and y, preserving the
original scan order and capitalization.

## Unset gender in numeric selectors

A numeric # selector reads the gender local at `0x0061c025` and
`0x0061c0ec` without writing it. The local is at entry ESP minus `0x148`.
The only store to it is `0x0061c061`, reached by both literal M/F/N selectors
and string-parameter digit selectors. No earlier callee receives this
local's address. Consequently, a first `$<#0:a:b:c>` has no game-defined
gender and its selected text depends on the old stack contents. The same
applies to three- and five-colon forms. One-colon numeric selectors depend
only on plural and have no output departure.

The rewrite starts gender at masculine/zero and retains subsequent explicit
gender choices. Differential tests plant all three stale genders and allow
a difference only after `0x0061c025` plus the respective gender-dependent
selection block (`0x0061c105`, `0x0061c10e`, or `0x0061c127`), without any
execution of `0x0061c061`. The affected generated cases have one-character
alternatives, so the allowance covers only their first output byte. The
existing stack audit identifies this unset read in `stack-sites.md`.

`text_first_digit` (`0x0062c700`) is shared with other text consumers and
returns the first ASCII decimal digit or null. `append_newline`
(`0x00601e00`) appends LF even when the existing text already ends in LF.

## Integer setter slot bound

The integer setter's bad-slot return block `0x0061c58b` cannot be reached by
its callers. Every direct call passes a literal slot below twenty or a
register with a constant reaching definition. The register cases are:
`0x00422e83` (EBX zeroed at `0x00422bc1`), `0x0046db00` (EBX zeroed at
`0x0046cf8e`), `0x004dea96` (EDI zeroed at `0x004dea33`), `0x004e9f4e`
(EBP zeroed at `0x004e990b`), `0x005241f3` (EBP set to one at `0x00524131`),
`0x0054d4a1` (EBX zeroed at `0x0054d3e9`), `0x005964da` (EBX zeroed at
`0x005964b3`), `0x005969cb` (EBX zeroed at `0x005969c2`), and `0x005df342`
(EDI set to one at `0x005df2bf`). A reverse walk of each caller's control
flow finds no other reaching write to that register. In particular the
variable EBP assignment at `0x00524163` belongs to the opposite branch
from the three text-parameter writes.


The link setter's direct callers use only slots zero and one. Its sole
register-index call (`0x00562cc0`) has only zeroing definitions of EDI
at `0x00562a49` and `0x00562c86`. The list setter has two callers, both
passing slot zero (`0x004b8905` and `0x00562a4c`). Their argument fixtures
therefore use those slots, rather than the arrays' unused capacity.

The integer values have no narrower general bound. Worker completion at
`0x00461af3..0x00461afc` passes the scenario's forest-shield rule directly;
`biq_rules_read` reads that signed 32-bit RULE field without a clamp. The
reset routine's clamp only initializes its default before the file read.
Slot fourteen is explicitly passed at `0x00491f53..0x00491f55`.

Link and list IDs come from `civilopedia_link` (`0x004cbba0`). Its maps start
at -1 and construction replaces present entries with their sorted row
index, so zero is a valid ID. The fixtures use -1 and small existing row
indices, rather than arbitrary integer bit patterns.

All 915 direct calls to the string setter pass -1 for both grammar
arguments. A backwards stack walk resolves literal pushes and the sixteen
calls that reuse a constant register. Five calls retain the -1 pushes
across civilization name queries: `0x0042ac26/0x0042ac5c` use vtable slot
0x0c (`0x0059c680`), `0x0042b161` uses 0x14 (`0x0059c6c0`), and
`0x0054df49/0x0054df94` use 0x08/0x18 (`0x00403630/0x0059c6e0`). Those
getters take no stack arguments. The call at `0x00564153` retains the
pushes at `0x00564140/0x00564142` across `government_leader_title`, which
pops only its own two arguments. No executable immediate or raw data word
takes the string setter's address, so there are no additional indirect
callers. The fixture therefore always inherits the defaults.

Those defaults can still select all three genders. Civilization noun and
adjective getters write RACE.gender (+0x914) and plural (+0x958); leader
name getters write RACE.leader_gender (+0x910) and singular. Custom player
leader getters at `0x0055a290/0x0055a2ea` instead use Player +0x11ac. These
file-backed fields, and their Save/Restore copies, supply the per-string
grammar used by snippet selectors.

The tester's higher numeric slots come from a concrete snapshot history,
rather than arbitrary integers: the 31-character name of a BIQ building
(`BuildingLayout::name[32]`, passed to the link setter by `0x004dd420`)
is saved and restored. Its bytes twenty through thirty-nine supply active
integer slots fifteen through nineteen; setters may then replace slots zero
through fourteen. In this history eighteen and nineteen are zero, while
fifteen through seventeen retain the text bytes. File tokens `$NUMJ` and
`$NUMBERC` still read the highest slot.

An address/reference audit of both the executable's instructions and its
raw data words finds no escaped pointer into the integer, link, gender or
plural arrays. Their only pointer-based writers are Save and Restore's
fixed-size copies; their indexed writers are the setters. The string buffer
starts immediately after the gender array and its setters write forwards.
String-setter callers include all ten slots (slot nine at `0x00513457`), so
the higher string genders and plurals can be set normally. The link setter
only has callers for slots zero and one; the remaining link entries retain
the loader's zeros, including across Save and Restore.

## Static text sprites

The three sprites at `0x00cc36ac` have CRT startup initializer/constructor/
atexit-register thunks at `0x0061c6c0`, `0x0061c720`, and `0x0061c780`.
They construct indices zero, two, and one, respectively. Each initializer
runs once in the CRT's process startup and registers its matching exit
callback once. The guard byte at `0x00cc36a8` starts zero; only these exit
callbacks set its bits one, two, and four. Atexit invokes them in reverse
registration order, so their prior guard values are six, four, and zero.
Their own bit is always clear on entry; there is no second destructor call
or reinitialization of these process-static objects.
