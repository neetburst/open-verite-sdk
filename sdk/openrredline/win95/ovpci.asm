; SPDX-License-Identifier: MIT
.386p
.model flat

W32_DEVICEIOCONTROL equ 23h
MAP_PHYS_TO_LINEAR equ 0001006ch

extrn _ovpci_ioctl:near

.data
public OVPCI_DDB
OVPCI_DDB label byte
    dd 0
    dw 0400h, 0
    db 1, 0
    dw 0
    db 'OVPCI   '
    dd 80000000h
    dd offset control
    dd 8 dup (0)
    dd 50726576h
    dd 80
    dd 52737631h, 52737632h, 52737633h

.code
control proc near
    cmp eax,W32_DEVICEIOCONTROL
    jne idle
    push esi
    call _ovpci_ioctl
    add esp,4
    test eax,eax
    jz idle
    stc
    ret
idle:
    xor eax,eax
    ret
control endp

; Read one PCI configuration dword and restore the address latch.
public _ovpci_config
_ovpci_config proc near
    mov ecx,[esp+4]
    pushfd
    cli
    mov dx,0cf8h
    in eax,dx
    xchg eax,ecx
    out dx,eax
    mov dx,0cfch
    in eax,dx
    xchg eax,ecx
    mov dx,0cf8h
    out dx,eax
    mov eax,ecx
    popfd
    ret
_ovpci_config endp

public _ovpci_map
_ovpci_map proc near
    push 0
    push dword ptr [esp+12]
    push dword ptr [esp+12]
    int 20h
    dd MAP_PHYS_TO_LINEAR
    add esp,12
    ret
_ovpci_map endp
end
