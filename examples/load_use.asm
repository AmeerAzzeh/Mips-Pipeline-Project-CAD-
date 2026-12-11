# Example 3: load-use hazard (1 stall even with forwarding)
# initial: $t1=8 $t3=100, Mem[8]=42
lw  $t0, 0($t1)
add $t2, $t0, $t3
