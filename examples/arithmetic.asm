# Example 1: simple arithmetic with a RAW dependency chain
# initial: $t0=5 $t1=7 $t2=3 $t3=15 $t4=16
add $s0, $t0, $t1
sub $s1, $s0, $t2
and $s2, $s1, $t3
or  $s3, $s2, $t4
