% z is defined as a sum that can never be 2 or less, and definitions are kept
% in the background, so the background alone is unsatisfiable.
array[1..3] of var 1..3: a;
var 1..2: z = a[1] + a[2] + a[3];
constraint a[1] < a[2];
solve satisfy;
