# what each process waits for, in a machine that has gone silent
set pagination off
set $i = 0
while $i < 12
  if the_processes[$i].in_use
    printf "%2d %-10s thread %d on %d news %d until %llx pc %llx x0 %llx x1 %llx x2 %llx x3 %llx vector %llx\n", $i, the_processes[$i].name, the_processes[$i].thread, the_processes[$i].on, the_processes[$i].news, the_processes[$i].wait_until, the_processes[$i].registers.pc, the_processes[$i].registers.x[0], the_processes[$i].registers.x[1], the_processes[$i].registers.x[2], the_processes[$i].registers.x[3], the_processes[$i].registers.vector
  end
  set $i = $i + 1
end
p locals[0].alarm
p locals[1].alarm
p locals[2].alarm
p locals[0].sleeps
p locals[1].sleeps
p locals[2].sleeps
p $CNTVCT_EL0
p $CNTV_CTL_EL0
p $CNTV_CVAL_EL0
info threads
