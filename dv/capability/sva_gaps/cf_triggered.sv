// Capability probe (must be rejected by xsim 2025.2): the sequence method
// .triggered in procedural code (IEEE 1800-2017 16.13.6).
module cf_triggered;
  logic clk = 0, a = 0, b = 0;
  int n = 0;
  default clocking cb @(posedge clk);
  endclocking
  sequence s_ab; a ##1 b; endsequence
  always @(posedge clk) if (s_ab.triggered) n++;
endmodule
