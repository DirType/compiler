.data
x: .word 0
y: .word 0
z: .word 0
w: .word 0

.text
.globl main

main:
  addiu $sp, $sp, -8
  sw $ra, 0($sp)
  sw $fp, 4($sp)
  move $fp, $sp
  addiu $sp, $sp, -256
  li $t0, 10
  la $t1, x
  move $t9, $t0
  move $t8, $t1
  sw $t9, 0($t8)
  move $t2, $t0
  li $t3, 20
  la $t4, y
  move $t9, $t3
  move $t8, $t4
  sw $t9, 0($t8)
  move $t5, $t3
  lw $t6, x
  lw $t7, y
  sw $t0, -4($fp)
  move $t0, $t6
  move $t9, $t7
  add $t0, $t0, $t9
  sw $t1, -8($fp)
  la $t1, z
  move $t9, $t0
  move $t8, $t1
  sw $t9, 0($t8)
  sw $t2, -12($fp)
  move $t2, $t0
  sw $t3, -16($fp)
  lw $t3, z
  sw $t4, -20($fp)
  li $t4, 2
  sw $t5, -24($fp)
  move $t5, $t3
  move $t9, $t4
  mul $t5, $t5, $t9
  sw $t6, -28($fp)
  la $t6, w
  move $t9, $t5
  move $t8, $t6
  sw $t9, 0($t8)
  sw $t7, -32($fp)
  move $t7, $t5
  sw $t0, -36($fp)
  lw $t0, w
  sw $t1, -40($fp)
  li $t1, 50
  move $t8, $t0
  move $t9, $t1
  slt $t9, $t9, $t8
  bne $t9, $zero, label1
  j label2
label1:
  sw $t2, -44($fp)
  li $t2, 1
  sw $t3, -48($fp)
  la $t3, x
  move $t9, $t2
  move $t8, $t3
  sw $t9, 0($t8)
  sw $t4, -52($fp)
  move $t4, $t2
  j label3
label2:
  sw $t5, -56($fp)
  li $t5, 0
  sw $t6, -60($fp)
  la $t6, x
  move $t9, $t5
  move $t8, $t6
  sw $t9, 0($t8)
  sw $t7, -64($fp)
  move $t7, $t5
label3:
label4:
  sw $t0, -68($fp)
  lw $t0, y
  sw $t1, -72($fp)
  li $t1, 0
  move $t8, $t0
  move $t9, $t1
  slt $t9, $t9, $t8
  bne $t9, $zero, label5
  j label6
label5:
  sw $t2, -76($fp)
  lw $t2, y
  sw $t3, -80($fp)
  li $t3, 1
  sw $t4, -84($fp)
  move $t4, $t2
  move $t9, $t3
  sub $t4, $t4, $t9
  sw $t5, -88($fp)
  la $t5, y
  move $t9, $t4
  move $t8, $t5
  sw $t9, 0($t8)
  sw $t6, -92($fp)
  move $t6, $t4
  sw $t7, -96($fp)
  lw $t7, z
  sw $t0, -100($fp)
  li $t0, 1
  sw $t1, -104($fp)
  move $t1, $t7
  move $t9, $t0
  add $t1, $t1, $t9
  sw $t2, -108($fp)
  la $t2, z
  move $t9, $t1
  move $t8, $t2
  sw $t9, 0($t8)
  sw $t3, -112($fp)
  move $t3, $t1
  j label4
label6:
  sw $t4, -116($fp)
  lw $t4, x
  move $sp, $fp
  lw $ra, 0($fp)
  lw $fp, 4($fp)
  addiu $sp, $sp, 8
  li $v0, 10
  syscall
