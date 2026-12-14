% Two MUSes: a and b cannot both be smaller than the other, nor can x and y.
% With a and b over 0..2000000000, Gecode proves the first one by slow bounds
% propagation, one step at a time, which takes seconds. It checks its time
% limit only between search nodes, never during propagation, so a check on
% both "up" and "down" runs far past --solver-timelimit.
var 0..2000000000: a;
var 0..2000000000: b;
constraint :: "up" a < b;
constraint :: "down" b < a;
var 1..10: x;
var 1..10: y;
constraint :: "less" x < y;
constraint :: "more" y < x;
solve satisfy;
