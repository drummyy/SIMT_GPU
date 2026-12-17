// Capability probe: concurrent assertions in a separate bind file, bound to
// the ports of sva_dut (project convention: assertions live only in bind
// files under dv/sva/). IEEE 1800-2017 clause 16 and 23.11 (bind).
//
// Every assertion has a fail action that counts and calls $error with a
// fixed tag, so the runner can count "Error: SVA_FAIL <name>" lines per
// assertion. a_noact deliberately has no action block, to record the
// simulator's default failure message. Counts are printed in a final block
// as "CAP_COUNT <name> <n>".
module sva_dut_sva (
    input logic       clk,
    input logic       rst_n,
    input logic       a,
    input logic       b,
    input logic       c,
    input logic       req,
    input logic       gnt,
    input logic       start,
    input logic       ack,
    input logic       go,
    input logic       busy,
    input logic       fin,
    input logic       hold,
    input logic       inj,
    input logic [7:0] d,
    input logic [7:0] q
);
  int n_ovl = 0, n_ovl_nd = 0, n_nov = 0, n_delay = 0, n_range = 0, n_unb = 0;
  int n_fell = 0, n_stable = 0, n_past = 0, n_assume = 0;
  int n_range_pass = 0;

  // Named sequence and parameterized named property.
  sequence s_gnt_window; ##[1:3] gnt; endsequence

  property p_req_gnt(logic r);
    @(posedge clk) disable iff (!rst_n) r |-> s_gnt_window;
  endproperty

  a_ovl :
  assert property (@(posedge clk) disable iff (!rst_n) a |-> b)
  else begin
    n_ovl++;
    $error("SVA_FAIL a_ovl");
  end

  // Same check without disable iff: proves the disable variant's stimulus is
  // a real violation.
  a_ovl_nd :
  assert property (@(posedge clk) a |-> b)
  else begin
    n_ovl_nd++;
    $error("SVA_FAIL a_ovl_nd");
  end

  a_nov :
  assert property (@(posedge clk) disable iff (!rst_n) a |=> c)
  else begin
    n_nov++;
    $error("SVA_FAIL a_nov");
  end

  a_delay :
  assert property (@(posedge clk) disable iff (!rst_n) $rose(start) |-> ##2 ack)
  else begin
    n_delay++;
    $error("SVA_FAIL a_delay");
  end

  // The pass action counts successes. xsim 2025.2 ignores cover property
  // (see the sva_gaps probe), so this count is the probe's cover substitute;
  // it must equal the number of non-vacuous successes.
  a_range :
  assert property (p_req_gnt(req)) n_range_pass++;
  else begin
    n_range++;
    $error("SVA_FAIL a_range");
  end

  // ##[1:$] in a property that can fail in finite time: busy must hold from
  // go until fin.
  a_unb :
  assert property (@(posedge clk) disable iff (!rst_n) go |-> busy throughout (##[1:$] fin))
  else begin
    n_unb++;
    $error("SVA_FAIL a_unb");
  end

  a_fell :
  assert property (@(posedge clk) disable iff (!rst_n) $fell(busy) |-> $past(fin))
  else begin
    n_fell++;
    $error("SVA_FAIL a_fell");
  end

  a_stable :
  assert property (@(posedge clk) disable iff (!rst_n) hold |=> $stable(d))
  else begin
    n_stable++;
    $error("SVA_FAIL a_stable");
  end

  a_past :
  assert property (@(posedge clk) disable iff (!rst_n) $past(rst_n) |-> q == $past(d))
  else begin
    n_past++;
    $error("SVA_FAIL a_past");
  end

  // In simulation an assume is checked like an assert (16.14.2).
  m_assume :
  assume property (@(posedge clk) disable iff (!rst_n) !(a && start))
  else begin
    n_assume++;
    $error("SVA_FAIL m_assume");
  end

  // No action block: default simulator message.
  a_noact :
  assert property (@(posedge clk) disable iff (!rst_n) !(b && c));

  initial $display("CAP_BIND %m");

  final begin
    $display("CAP_COUNT a_ovl %0d", n_ovl);
    $display("CAP_COUNT a_ovl_nd %0d", n_ovl_nd);
    $display("CAP_COUNT a_nov %0d", n_nov);
    $display("CAP_COUNT a_delay %0d", n_delay);
    $display("CAP_COUNT a_range %0d", n_range);
    $display("CAP_COUNT a_unb %0d", n_unb);
    $display("CAP_COUNT a_fell %0d", n_fell);
    $display("CAP_COUNT a_stable %0d", n_stable);
    $display("CAP_COUNT a_past %0d", n_past);
    $display("CAP_COUNT m_assume %0d", n_assume);
    $display("CAP_COUNT a_range_pass %0d", n_range_pass);
  end
endmodule

bind sva_dut sva_dut_sva u_sva (.*);
