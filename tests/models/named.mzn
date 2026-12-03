% An unsatisfiable model whose constraints carry constraint names, for
% checking how names appear in brief output.
array[1..3] of var 1..2: x;

constraint :: "first" x[1] < x[2];
constraint :: "steps" forall(i in 2..2)(x[i] < x[i + 1]);

solve satisfy;
