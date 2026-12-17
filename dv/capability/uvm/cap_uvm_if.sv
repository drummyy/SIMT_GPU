// Capability probe: interface for the UVM probe, with a modport and a
// clocking block per side (IEEE 1800-2017 clauses 14 and 25).
interface cap_uvm_if (
    input logic clk
);
  logic       rst_n;
  logic       in_valid;
  logic [7:0] in_data;
  logic       out_valid;
  logic [7:0] out_data;

  clocking drv_cb @(posedge clk);
    default input #1step output #1;
    output in_valid, in_data;
  endclocking

  clocking mon_cb @(posedge clk);
    default input #1step;
    input out_valid, out_data;
  endclocking

  modport dut(input clk, rst_n, in_valid, in_data, output out_valid, out_data);
endinterface
