// Capability probe: UVM top. Puts the virtual interface into config_db
// (unless +CAP_NO_VIF) and calls run_test(); the test comes from
// +UVM_TESTNAME.
module cap_uvm_top;
  import uvm_pkg::*;
  import cap_uvm_pkg::*;

  logic clk = 0;
  always #5ns clk = ~clk;

  cap_uvm_if bus (.clk(clk));
  cap_uvm_dut u_dut (.bus(bus.dut));

  initial begin
    bus.rst_n = 0;
    repeat (3) @(posedge clk);
    bus.rst_n <= 1;
  end

  initial begin
    int no_vif;
    if (!$value$plusargs("CAP_NO_VIF=%d", no_vif)) no_vif = 0;
    if (no_vif == 0)
      uvm_config_db#(virtual cap_uvm_if)::set(null, "uvm_test_top.env.agt.*", "vif", bus);
    run_test();
  end
endmodule
