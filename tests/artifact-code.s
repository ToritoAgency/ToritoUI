.intel_syntax noprefix
.text
.global _start
_start:
 push rbx
 sub rsp, 0x40
 mov ebx, 66
loop_start:
 lea rcx, [rip + filename]
 mov edx, 0x40000000
 xor r8d, r8d
 xor r9d, r9d
 mov qword ptr [rsp+0x20], 2
 mov qword ptr [rsp+0x28], 0x80
 mov qword ptr [rsp+0x30], 0
 call qword ptr [rip + create_iat]
 mov rcx, rax
 mov [rsp+0x38], rax
 lea rdx, [rip + payload]
 mov r8d, 6
 lea r9, [rsp+0x34]
 mov qword ptr [rsp+0x20], 0
 call qword ptr [rip + write_iat]
 mov rcx, [rsp+0x38]
 call qword ptr [rip + close_iat]
 dec ebx
 jnz loop_start
 add rsp, 0x40
 pop rbx
 ret
filename: .asciz "C:\\drop.bin"
payload: .ascii "hello!"
.org 0x100
.long 0x1140, 0, 0, 0x1180, 0x1160
.long 0,0,0,0,0
.org 0x140
.quad 0x11a0, 0x11b0, 0x11c0, 0
.org 0x160
create_iat: .quad 0x11a0
write_iat: .quad 0x11b0
close_iat: .quad 0x11c0
.quad 0
.org 0x180
.asciz "kernel32.dll"
.org 0x1a0
.short 0
.asciz "CreateFileA"
.org 0x1b0
.short 0
.asciz "WriteFile"
.org 0x1c0
.short 0
.asciz "CloseHandle"
