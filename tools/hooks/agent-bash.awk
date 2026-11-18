# The check of tools/hooks/agent-bash.sh, whose header says what it refuses.
# Its input is the hook's JSON; it prints why the command line is refused, or
# nothing.

{ input = input $0 "\n" }

function refuse(why) {
	print why
	found = 1
	exit
}

# A JSON string's text. An escaped backslash is set aside first, so that what
# follows it is no escape.
function unescape(s,    out, i, code) {
	gsub(/\\\\/, "\001", s)
	gsub(/\\n/, "\n", s)
	gsub(/\\t/, "\t", s)
	gsub(/\\r/, "\r", s)
	gsub(/\\[bf]/, " ", s)
	gsub(/\\"/, "\"", s)
	gsub(/\\\//, "/", s)
	out = ""
	while ((i = index(s, "\\u")) > 0) {
		code = hex(substr(s, i + 2, 4))
		out = out substr(s, 1, i - 1) (code < 128 && code > 0 ? sprintf("%c", code) : "?")
		s = substr(s, i + 6)
	}
	s = out s
	gsub(/\001/, "\\\\", s)
	return s
}

function hex(s,    n, i, d) {
	n = 0
	for (i = 1; i <= length(s); i++) {
		d = index("0123456789abcdef", tolower(substr(s, i, 1)))
		if (d == 0) return 0
		n = n * 16 + d - 1
	}
	return n
}

function base(w) {
	sub(/.*\//, "", w)
	return w
}

# A long option or its abbreviation, which git takes while unambiguous.
function no_verify(t) {
	return length(t) >= 7 && index("--no-verify", t) == 1
}

function hooks_path(v) {
	return tolower(v) ~ /^core\.hookspath(=|$)/
}

# The line of `s` that holds its character at `i`, of the lines that start at off[].
function line_of(i, off, nlines,    lo, hi, mid) {
	lo = 1; hi = nlines
	while (lo < hi) {
		mid = int((lo + hi + 1) / 2)
		if (off[mid] <= i) lo = mid
		else hi = mid - 1
	}
	return lo
}

# The words of `s`, one simple command at a time, to look().
function split_commands(s, depth,    n, w, i, L, c, d, e, cur, inword, j, heredocs, nh, h, line, strip, delim, lines, off, nlines, k, pos) {
	n = 0; cur = ""; inword = 0; nh = 0
	L = length(s)
	nlines = split(s, lines, "\n")
	pos = 1
	for (k = 1; k <= nlines; k++) { off[k] = pos; pos += length(lines[k]) + 1 }
	i = 1
	while (i <= L) {
		c = substr(s, i, 1)
		if (c == " " || c == "\t") {
			if (inword) { w[++n] = cur; cur = ""; inword = 0 }
			i++
		} else if (c == "\n" || c == ";" || c == "&" || c == "|" || c == "(" || c == ")" || c == "`" || c == "{" && !inword || c == "}" && !inword) {
			if (inword) { w[++n] = cur; cur = ""; inword = 0 }
			look(w, n, depth); n = 0
			# The text of a here-document, after the line that starts it.
			if (c == "\n" && nh) {
				k = line_of(i, off, nlines)
				for (h = 1; h <= nh; h++) {
					strip = substr(heredocs[h], 1, 1) == "-"
					delim = substr(heredocs[h], 2)
					for (k++; k <= nlines; k++) {
						line = lines[k]
						if (strip) sub(/^\t+/, "", line)
						if (line == delim) break
					}
				}
				i = k < nlines ? off[k + 1] - 1 : L
				nh = 0
			}
			i++
		} else if (c == "<" && substr(s, i, 3) == "<<<") {
			if (inword) { w[++n] = cur; cur = ""; inword = 0 }
			i += 3
		} else if (c == "<" && substr(s, i, 2) == "<<") {
			if (inword) { w[++n] = cur; cur = ""; inword = 0 }
			i += 2
			strip = substr(s, i, 1) == "-"
			if (strip) i++
			while (substr(s, i, 1) == " " || substr(s, i, 1) == "\t") i++
			delim = ""
			while (i <= L && substr(s, i, 1) !~ /[ \t\n;&|()<>]/) {
				d = substr(s, i, 1)
				if (d != "\"" && d != "'" && d != "\\") delim = delim d
				i++
			}
			heredocs[++nh] = (strip ? "-" : "+") delim
		} else if (c == "<" || c == ">") {
			if (inword) { w[++n] = cur; cur = ""; inword = 0 }
			i++
		} else if (c == "#" && !inword) {
			k = line_of(i, off, nlines)
			i = k < nlines ? off[k + 1] - 1 : L + 1
		} else if (c == "$" && substr(s, i + 1, 1) == "(") {
			if (inword) { w[++n] = cur; cur = ""; inword = 0 }
			look(w, n, depth); n = 0
			i += 2
		} else if (c == "'") {
			j = index(substr(s, i + 1), "'")
			if (j == 0) j = L - i + 1
			cur = cur substr(s, i + 1, j - 1); inword = 1
			i += j + 1
		} else if (c == "\"") {
			inword = 1
			i++
			while (i <= L) {
				d = substr(s, i, 1)
				if (d == "\"") { i++; break }
				if (d == "\\" && i < L) {
					e = substr(s, i + 1, 1)
					cur = cur (e ~ /[$`"\\\n]/ ? e : d e)
					i += 2
					continue
				}
				cur = cur d
				i++
			}
		} else if (c == "\\") {
			if (substr(s, i + 1, 1) != "\n") { cur = cur substr(s, i + 1, 1); inword = 1 }
			i += 2
		} else {
			cur = cur c; inword = 1
			i++
		}
	}
	if (inword) w[++n] = cur
	look(w, n, depth)
}

function assignment(t) {
	if (t !~ /^[A-Za-z_][A-Za-z0-9_]*=/) return 0
	if (t ~ /^GIT_CONFIG/ && tolower(t) ~ /core\.hookspath/) refuse("it sets core.hooksPath (" t ")")
	return 1
}

function look(w, n, depth,    k, name, j, t) {
	k = 1
	while (k <= n && assignment(w[k])) k++
	while (k <= n && base(w[k]) ~ /^(env|command|exec|nohup|time|sudo|nice)$/) {
		k++
		while (k <= n && (w[k] ~ /^-/ || assignment(w[k]))) k += w[k] ~ /^-[nugC]$/ ? 2 : 1
	}
	if (k > n) return
	name = base(w[k])
	if (name ~ /^(ba|z|da|k)?sh$/) {
		for (j = k + 1; j < n; j++) {
			if (w[j] ~ /^-[A-Za-z]*c[A-Za-z]*$/ && depth < 3) { split_commands(w[j + 1], depth + 1); return }
			if (w[j] !~ /^-/) return
		}
		return
	}
	if (name != "git") return
	for (k++; k <= n; k++) {
		t = w[k]
		if (t == "-c" || t == "--config-env") {
			if (hooks_path(w[k + 1])) refuse("it sets core.hooksPath (git " t " " w[k + 1] ")")
			k++
		} else if (t ~ /^--config-env=/) {
			if (hooks_path(substr(t, 14))) refuse("it sets core.hooksPath (git " t ")")
		} else if (t == "-C" || t == "--git-dir" || t == "--work-tree" || t == "--namespace" || t == "--super-prefix") {
			k++
		} else if (t !~ /^-/) {
			break
		}
	}
	if (k > n) return
	if (w[k] == "commit") commit(w, n, k)
	else if (w[k] == "push" || w[k] == "merge") {
		for (j = k + 1; j <= n && w[j] != "--"; j++)
			if (no_verify(w[j])) refuse("git " w[k] " " w[j] " skips the hooks")
	} else if (w[k] == "config") config(w, n, k)
}

function commit(w, n, k,    j, t, p, ch) {
	for (j = k + 1; j <= n; j++) {
		t = w[j]
		if (t == "--") return
		if (no_verify(t)) refuse("git commit " t " skips the hooks")
		if (t ~ /^--(message|file|author|date|reuse-message|reedit-message|fixup|squash|template|cleanup|trailer|pathspec-from-file)$/) {
			j++
		} else if (t ~ /^-[^-]/) {
			# A cluster of short options: -n is --no-verify, and the rest of
			# the cluster or the next word is an argument of -m and the like.
			for (p = 2; p <= length(t); p++) {
				ch = substr(t, p, 1)
				if (ch == "n") refuse("git commit " t " (-n, --no-verify) skips the hooks")
				if (index("mFcCt", ch)) { if (p == length(t)) j++; break }
				if (index("Su", ch)) break
			}
		}
	}
}

function config(w, n, k,    j, t, changes, reads, pos, np) {
	changes = 0; reads = 0; np = 0
	for (j = k + 1; j <= n; j++) {
		t = w[j]
		if (t ~ /^--(unset|unset-all|add|replace-all)$/) changes = 1
		else if (t ~ /^(-f|--file|--blob|--type|--default|--comment|--value)$/) j++
		else if (t ~ /^--get/ || t == "-l" || t == "--list") reads = 1
		else if (t !~ /^-/) pos[++np] = t
	}
	if (np >= 2 && (pos[1] == "set" || pos[1] == "unset") && hooks_path(pos[2]))
		refuse("git config " pos[1] " " pos[2] " changes where the hooks are")
	if (np >= 1 && hooks_path(pos[1]) && (changes || np >= 2 && !reads))
		refuse("git config " pos[1] " changes where the hooks are")
}

END {
	if (found) exit
	if (!match(input, /"command"[ \t\r\n]*:[ \t\r\n]*"([^"\\]|\\.)*"/)) exit
	s = substr(input, RSTART, RLENGTH)
	sub(/^"command"[ \t\r\n]*:[ \t\r\n]*"/, "", s)
	split_commands(unescape(substr(s, 1, length(s) - 1)), 0)
}
