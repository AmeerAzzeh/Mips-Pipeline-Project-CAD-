# Branches, a loop and a jump
addi $t0, $zero, 5
addi $t1, $zero, 5
beq  $t0, $t1, equal
addi $t2, $zero, 100   # wrong path: flushed
equal:
addi $t3, $zero, 0
addi $t4, $zero, 3
loop:
addi $t3, $t3, 2
addi $t4, $t4, -1
bne  $t4, $zero, loop
j    done
addi $t5, $zero, 1     # wrong path: flushed
done:
sw   $t3, 0($zero)
