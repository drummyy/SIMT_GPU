// Capability probe (must be rejected by xsim 2025.2): default disable iff
// (IEEE 1800-2017 16.15).
module cf_default_disable;
  logic clk = 0, rst_n = 0, a = 0, b = 0;
  default clocking cb @(posedge clk);
  endclocking
  default disable iff (!rst_n); a_dd :
  assert property (a |-> b);
endmodule
