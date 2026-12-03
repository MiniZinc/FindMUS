% Two MUSes: x and y cannot both be smaller than the other, and 6 pigeons do
% not fit in 5 holes. The whole model fails at once, but checks on subsets
% of the pigeonhole constraints take several milliseconds, so it shows
% whether --adapt-timelimit leaves enough time for them.
int: n = 6;
array[1..n] of var 1..n-1: p;
constraint :: "holes" forall (i, j in 1..n where i < j) (p[i] != p[j]);
var 1..10: x;
var 1..10: y;
constraint :: "less" x < y;
constraint :: "more" y < x;
solve satisfy;
