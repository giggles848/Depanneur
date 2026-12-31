/* Starts a DOL file that has already been read into memory. This routine is copied to high memory first, because
   loading the new program writes over the memory Depanneur itself is using. It only uses relative branches, so it
   runs from wherever it is copied. Interrupts must be off.

   r3 = the whole DOL file in memory
   r4 = a filled-in struct __argv (six words) for the new program

   DOL header: 18 section offsets at 0x00, 18 load addresses at 0x48, 18 sizes at 0x90,
   BSS address at 0xD8, BSS size at 0xDC, entry point at 0xE0. */

	.text
	.align 2
	.globl booter_start
	.globl booter_end

booter_start:
	mr	30, 3
	mr	31, 4

	/* clear BSS first, since a section may sit inside its range */
	lwz	5, 0xD8(30)
	lwz	6, 0xDC(30)
	cmpwi	6, 0
	beq	2f
	mr	12, 5
	mr	9, 6
	mtctr	6
	li	7, 0
1:	stb	7, 0(5)
	addi	5, 5, 1
	bdnz	1b
	bl	flush

	/* copy every section that has a size */
2:	li	29, 0
3:	add	8, 30, 29
	lwz	9, 0x90(8)
	cmpwi	9, 0
	beq	5f
	lwz	10, 0x00(8)
	add	10, 10, 30
	lwz	11, 0x48(8)
	mr	12, 11
	mtctr	9
4:	lbz	0, 0(10)
	stb	0, 0(11)
	addi	10, 10, 1
	addi	11, 11, 1
	bdnz	4b
	bl	flush
5:	addi	29, 29, 4
	cmpwi	29, 72
	blt	3b

	/* hand over the command line if the program says it takes one ("_arg" after its first instruction) */
	lwz	28, 0xE0(30)
	lwz	0, 4(28)
	lis	5, 0x5f61
	ori	5, 5, 0x7267
	cmpw	0, 5
	bne	7f
	li	6, 6
	mtctr	6
	mr	10, 31
	addi	11, 28, 8
6:	lwz	0, 0(10)
	stw	0, 0(11)
	addi	10, 10, 4
	addi	11, 11, 4
	bdnz	6b
	addi	12, 28, 8
	li	9, 24
	bl	flush

7:	sync
	isync
	mtctr	28
	bctr

/* writes the data cache out and drops the instruction cache for r9 bytes at r12 */
flush:
	add	9, 12, 9
	rlwinm	12, 12, 0, 0, 26
8:	dcbst	0, 12
	sync
	icbi	0, 12
	addi	12, 12, 32
	cmplw	12, 9
	blt	8b
	sync
	isync
	blr
booter_end:
