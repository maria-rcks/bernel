; What the boot program needs besides Blood: the functions LLVM calls by itself, and a page for its variables.
; This is LLVM IR and not Blood because Blood has no inline assembly, no globals, and can't define these names.

target triple = "x86_64-unknown-windows"

@loader_page = hidden global [8192 x i8] zeroinitializer, align 4096

declare void @bn_loader_trap(i64, i64, i64, i64)

define ptr @memcpy(ptr %d, ptr %s, i64 %n) nounwind {
  %r = call { ptr, ptr, i64 } asm sideeffect "rep movsb", "={di},={si},={cx},0,1,2,~{memory}"(ptr %d, ptr %s, i64 %n)
  ret ptr %d
}

define ptr @memmove(ptr %d, ptr %s, i64 %n) nounwind {
  %a = ptrtoint ptr %d to i64
  %b = ptrtoint ptr %s to i64
  %gap = sub i64 %a, %b
  %over = icmp ult i64 %gap, %n
  br i1 %over, label %back, label %ahead
ahead:
  %r = call { ptr, ptr, i64 } asm sideeffect "rep movsb", "={di},={si},={cx},0,1,2,~{memory}"(ptr %d, ptr %s, i64 %n)
  ret ptr %d
back:
  %last = add i64 %n, -1
  %de = getelementptr i8, ptr %d, i64 %last
  %se = getelementptr i8, ptr %s, i64 %last
  %q = call { ptr, ptr, i64 } asm sideeffect "std; rep movsb; cld", "={di},={si},={cx},0,1,2,~{memory},~{flags}"(ptr %de, ptr %se, i64 %n)
  ret ptr %d
}

define ptr @memset(ptr %d, i32 %v, i64 %n) nounwind {
  %b = trunc i32 %v to i8
  %r = call { ptr, i64 } asm sideeffect "rep stosb", "={di},={cx},0,1,{al},~{memory}"(ptr %d, i64 %n, i8 %b)
  ret ptr %d
}

define hidden void @__blood_trap_bounds(ptr %s, i64 %a, i64 %b) noreturn nounwind {
  %p = ptrtoint ptr %s to i64
  call void @bn_loader_trap(i64 %p, i64 %a, i64 %b, i64 1)
  unreachable
}
define hidden void @__blood_trap_bounds_check(ptr %s) noreturn nounwind {
  %p = ptrtoint ptr %s to i64
  call void @bn_loader_trap(i64 %p, i64 0, i64 0, i64 1)
  unreachable
}
define hidden void @__blood_trap_integer_overflow(ptr %s) noreturn nounwind {
  %p = ptrtoint ptr %s to i64
  call void @bn_loader_trap(i64 %p, i64 0, i64 0, i64 2)
  unreachable
}
define hidden void @__blood_trap_overflow_among(ptr %s) noreturn nounwind {
  %p = ptrtoint ptr %s to i64
  call void @bn_loader_trap(i64 %p, i64 0, i64 0, i64 3)
  unreachable
}
define hidden void @__blood_trap_division_by_zero(ptr %s) noreturn nounwind {
  %p = ptrtoint ptr %s to i64
  call void @bn_loader_trap(i64 %p, i64 0, i64 0, i64 4)
  unreachable
}
define hidden void @__blood_trap_shift_out_of_bounds(ptr %s) noreturn nounwind {
  %p = ptrtoint ptr %s to i64
  call void @bn_loader_trap(i64 %p, i64 0, i64 0, i64 5)
  unreachable
}
