% An unsatisfiable model whose constraint and expression names contain
% characters that need escaping in JSON and HTML: quotes, a backslash,
% a newline and angle brackets.
array[1..4] of var 1..3: x;

constraint :: "all \"different\" \\ <rows>\nsecond line"
  forall(i, j in 1..4 where i < j)(x[i] != x[j] :: "pair\n(\(i),\(j))");

constraint :: "ordered" x[1] < x[2];

solve satisfy;
