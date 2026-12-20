! program entry, the same steps as the CIC's own programs
	.text
	.global	_start
_start:
	mov.l	r0,@-r15
	mov.l	.L_fpscr,r1
	mov.l	.L_fpval,r4
	jsr	@r1
	nop
	mov.l	@(4,r15),r4
	mov	r15,r5
	add	#8,r5
	mov	r4,r6
	shll2	r6
	add	#4,r6
	add	r5,r6
	mov	r4,r10
	mov	r5,r11
	mov	r6,r12
	mov	r6,r7
1:	mov.l	@r7,r1
	tst	r1,r1
	bf.s	1b
	add	#4,r7
	mov.l	.L_init_libc,r0
	jsr	@r0
	nop
	mov	r10,r4
	mov	r11,r5
	mov.l	.L_main,r1
	jsr	@r1
	mov	r12,r6
	mov.l	.L_exit,r1
	jmp	@r1
	mov	r0,r4
	.align	2
.L_fpscr:	.long	__set_fpscr
.L_fpval:	.long	0xC0000
.L_init_libc:	.long	_init_libc
.L_main:	.long	main
.L_exit:	.long	exit
