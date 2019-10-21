import re
import sys

from pprint import pprint

# Add extra ts here to visualize them in the stack
extra_ts_with_labels = [
  (322741576896000, "MajorGC End")
]

extra_ts = [x[0] for x in extra_ts_with_labels]

write = lambda x: sys.stdout.write(x)

levels = []
labels = []
all_ts = []
with open('stack.txt') as f:
  for line in f:
    res = re.search('lvl \d+: (.*) \[(-?\d+), (-?\d+)\]', line)
    if res is not None:
      (label, a, b) = res.groups()
      labels.append(label)
      int_bounds = (int(a), int(b))
      levels.append(int_bounds)
      all_ts.extend(int_bounds)

print levels
all_ts = [x for x in all_ts if x != -1]
all_ts.extend(extra_ts)
all_ts.sort()
print all_ts
min_ts = min(all_ts)
max_ts = max(all_ts)
pretty_ts = lambda x: (x - min_ts) / 1000 if x != -1 else "?"
pretty_levels = [(pretty_ts(x[0]), pretty_ts(x[1])) for x in levels]

print "Raw Timestamps:"
pprint(list(enumerate(levels)))
print "min_ts = ", min_ts

print "Pretty Timestamps:"
pprint(list(enumerate(pretty_levels)))
print "Extra:"
pprint([pretty_ts(t) for t in extra_ts])
print ""

print "Graphical View (Correct in order but not in scale):"
extra_ts_indices = [all_ts.index(ts) for ts in extra_ts]
for level, bounds in enumerate(levels):
  open_pos = all_ts.index(bounds[0])
  if bounds[1] != -1:
    close_symbol = "]"
    close_pos = all_ts.index(bounds[1])
  else:
    close_symbol = "?"
    # Find bound from parent level
    for i in reversed(range(0, level)):
      level_end = levels[i][1]
      if level_end != -1 and level_end > bounds[0]:
        close_pos = all_ts.index(level_end)
        break
    else:
      close_pos = len(all_ts)
  write("Level %3d: " % level)
  open_symbol = '['
  if bounds[0] == bounds[1]: open_symbol = 'I' # Instant event
  for pos in xrange(len(all_ts) + 1):
    if pos == open_pos: write(open_symbol)
    elif pos == close_pos: write(close_symbol)
    elif pos in extra_ts_indices: write("|")
    else: write(" ")
  write("  %s\n" % labels[level])

write("Extra ts : ")
for i in xrange(len(all_ts)):
  if i in extra_ts_indices:
    write("%d" % (extra_ts_indices.index(i) + 1))
  else:
    write(" ")

print ""
print "Extra ts Labels:"
pprint(list(enumerate(extra_ts_with_labels, 1)))
