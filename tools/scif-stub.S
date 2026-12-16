! Minimal "is hpcboot jumping into my code?" test for the Jornada 6xx.
! Prints a line on the SCIF (external serial port, 19200 as set up by hpcboot) forever.
! Build as an ELF at the address of the kernel you are testing, e.g.:
!   sh3-linux-musl-gcc -m3 -nostdlib -static -Wl,-Ttext=0x8c800000 -Wl,-e,_start -o stub.elf scif-stub.S
! Boot it with hpcboot like a kernel; the line appears in the serial log if the jump worked.
	.text
	.global _start
_start:
	mov.l	L_sr, r0	! MD=1, BL=1, IMASK=15: no interrupts, no exceptions to CE
	ldc	r0, sr
1:	mova	L_msg, r0
	mov	r0, r4
2:	mov.b	@r4+, r0
	extu.b	r0, r0
	cmp/eq	#0, r0
	bt	4f
	mov.l	L_tdr, r1
	mov.l	L_ssr, r2
3:	mov.w	@r2, r3		! wait for TDFE (bit 5)
	mov	#0x20, r5
	tst	r5, r3
	bt	3b
	mov.b	r0, @r1
	mov.w	@r2, r3
	mov	#0x9f, r5
	extu.b	r5, r5
	and	r5, r3
	mov.w	r3, @r2
	bra	2b
	 nop
4:	mov.l	L_delay, r6
5:	dt	r6
	bf	5b
	bra	1b
	 nop
	.align	2
L_sr:	.long	0x500000f0
L_tdr:	.long	0xa4000156
L_ssr:	.long	0xa4000158
L_delay:	.long	3000000
L_msg:	.asciz	"STUB OK: hpcboot jumped into our code\r\n"
