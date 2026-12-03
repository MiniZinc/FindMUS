% Two MUSes: x and y cannot both be smaller than the other, and n pigeons do
% not fit in n - 1 holes. The whole model fails at once, but checks on subsets
% of the pigeonhole constraints take longer: a few milliseconds with n = 6
% (pigeonhole_6.dzn), over a second with n = 9 (pigeonhole_9.dzn), and with
% n = 10 (pigeonhole_10.dzn) Gecode runs on for many seconds past its limit.
int: n;
array[1..n] of var 1..n-1: p;
constraint :: "holes" forall (i, j in 1..n where i < j) (p[i] != p[j]);
var 1..10: x;
var 1..10: y;
constraint :: "less" x < y;
constraint :: "more" y < x;
solve satisfy;
