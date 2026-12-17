// Capability probe (must be rejected by xsim 2025.2): a named sequence used
// as an event control (IEEE 1800-2017 9.4.2.4).
module cf_seq_event;
  logic clk = 0, a = 0, b = 0;
  int n = 0;
  default clocking cb @(posedge clk);
  endclocking
  sequence s_ab; a ##1 b; endsequence
  always @(s_ab) n++;
endmodule
