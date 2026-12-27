.file 1 "<unknown>"
.section ".data.strdata.1"
.balign 8
strdata.1:
	.ascii "/src/installer/windows/portable/hello.vit"
/* end data */

.section ".data.strliteral.0"
.balign 8
strliteral.0:
	.quad strdata.1+0
	.quad 41
	.quad 41
/* end data */

.section ".data.strdata.7"
.balign 8
strdata.7:
	.ascii "Hello from Vitte on Windows!"
/* end data */

.file 2 "/src/installer/windows/portable/hello.vit"
.section ".data.strliteral.6"
.balign 8
strliteral.6:
	.quad strdata.7+0
	.quad 28
	.quad 28
/* end data */

.section ".text.main","ax"
.balign 16
.globl main
main:
	endbr64
	pushq %rbp
	movq %rsp, %rbp
	.loc 2 2 1
	.loc 2 2 5
	.loc 2 2 13
	movq strliteral.6(%rip), %rdx
	movq strliteral.6+8(%rip), %r8
	subq $32, %rsp
	movl $1, %r9d
	movl $1, %ecx
	callq vitte_io_output_string
	subq $-32, %rsp
	movl $0, %eax
	leave
	ret
/* end function main */

