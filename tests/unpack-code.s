.intel_syntax noprefix
.text
.global _start
_start:
 sub rsp, 0x28
 xor ecx, ecx
 mov edx, 0x1000
 mov r8d, 0x3000
 mov r9d, 0x40
 call qword ptr [rip + alloc_iat]
 mov byte ptr [rax], 0xc3
 call rax
 add rsp, 0x28
 ret
.org 0x100
.long 0x1140, 0, 0, 0x1180, 0x1160
.long 0,0,0,0,0
.org 0x140
.quad 0x1190, 0
.org 0x160
alloc_iat: .quad 0x1190, 0
.org 0x180
.asciz "kernel32.dll"
.org 0x190
.short 0
.asciz "VirtualAlloc"
