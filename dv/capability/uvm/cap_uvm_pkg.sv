// Capability probe: UVM 1.2 on xsim. One small agent (sequencer, driver,
// monitor), a scoreboard fed through analysis ports, and tests that each
// exercise one UVM mechanism, selected with +UVM_TESTNAME.
//
// Tests:
//   cap_pass_test        20 items through the DUT; scoreboard must see 20
//                        matches; phase order, config_db, verbosity checked
//   cap_type_ovr_test    type override driver -> cap_driver2 (still correct)
//   cap_inst_ovr_test    instance override of the monitor -> cap_monitor2
//   cap_bad_drv_test     type override with a corrupting driver: the
//                        scoreboard must report exactly 20 mismatches
//   cap_bad_inst_test    instance override with a wrong path: the type check
//                        must report exactly 1 error
//   cap_noobj_test       raises no objection: run ends at time 0, the count
//                        check must report 1 error
//   cap_fatal_test       uvm_fatal in run_phase
//   cap_nodpi_test       uvm_hdl_read and a regex config_db path (need the
//                        UVM DPI layer) next to a glob path
// The top module skips the config_db set of the virtual interface when
// +CAP_NO_VIF is given: the driver must then end the run with uvm_fatal.
package cap_uvm_pkg;
  import uvm_pkg::*;
  `include "uvm_macros.svh"

  localparam int NITEMS = 20;

  // ------------------------------------------------------------------ item
  class cap_item extends uvm_sequence_item;
    rand bit [7:0] data;
    `uvm_object_utils_begin(cap_item)
      `uvm_field_int(data, UVM_ALL_ON)
    `uvm_object_utils_end
    function new(string name = "cap_item");
      super.new(name);
    endfunction
  endclass

  // ------------------------------------------------------------- sequence
  class cap_seq extends uvm_sequence #(cap_item);
    `uvm_object_utils(cap_seq)
    int num_items = 1;
    function new(string name = "cap_seq");
      super.new(name);
    endfunction
    task body();
      repeat (num_items) begin
        cap_item it;
        it = cap_item::type_id::create("it");
        start_item(it);
        if (!it.randomize()) `uvm_error("RAND", "item randomize failed")
        finish_item(it);
      end
    endtask
  endclass

  // --------------------------------------------------------------- driver
  class cap_driver extends uvm_driver #(cap_item);
    `uvm_component_utils(cap_driver)
    virtual cap_uvm_if vif;
    uvm_analysis_port #(cap_item) ap;  // what was driven, for the scoreboard
    function new(string name, uvm_component parent);
      super.new(name, parent);
    endfunction
    function void build_phase(uvm_phase phase);
      super.build_phase(phase);
      ap = new("ap", this);
      if (!uvm_config_db#(virtual cap_uvm_if)::get(this, "", "vif", vif))
        `uvm_fatal("NOVIF", "no virtual interface in config_db for the driver")
    endfunction
    // The value put on the bus; cap_bad_driver corrupts it.
    virtual function bit [7:0] bus_value(bit [7:0] d);
      return d;
    endfunction
    task run_phase(uvm_phase phase);
      vif.drv_cb.in_valid <= 1'b0;
      @(posedge vif.rst_n);
      forever begin
        seq_item_port.get_next_item(req);
        @(vif.drv_cb);
        vif.drv_cb.in_valid <= 1'b1;
        vif.drv_cb.in_data  <= bus_value(req.data);
        ap.write(req);
        @(vif.drv_cb);
        vif.drv_cb.in_valid <= 1'b0;
        seq_item_port.item_done();
      end
    endtask
  endclass

  class cap_driver2 extends cap_driver;
    `uvm_component_utils(cap_driver2)
    function new(string name, uvm_component parent);
      super.new(name, parent);
    endfunction
  endclass

  class cap_bad_driver extends cap_driver;
    `uvm_component_utils(cap_bad_driver)
    function new(string name, uvm_component parent);
      super.new(name, parent);
    endfunction
    virtual function bit [7:0] bus_value(bit [7:0] d);
      return d ^ 8'h01;
    endfunction
  endclass

  // -------------------------------------------------------------- monitor
  class cap_monitor extends uvm_monitor;
    `uvm_component_utils(cap_monitor)
    virtual cap_uvm_if vif;
    uvm_analysis_port #(cap_item) ap;
    function new(string name, uvm_component parent);
      super.new(name, parent);
    endfunction
    function void build_phase(uvm_phase phase);
      super.build_phase(phase);
      ap = new("ap", this);
      if (!uvm_config_db#(virtual cap_uvm_if)::get(this, "", "vif", vif))
        `uvm_fatal("NOVIF", "no virtual interface in config_db for the monitor")
    endfunction
    task run_phase(uvm_phase phase);
      forever begin
        @(vif.mon_cb);
        if (vif.mon_cb.out_valid) begin
          cap_item it;
          it = cap_item::type_id::create("it");
          it.data = vif.mon_cb.out_data;
          `uvm_info("MON", $sformatf("CAP_HIGH_MSG observed %02h", it.data), UVM_HIGH)
          ap.write(it);
        end
      end
    endtask
  endclass

  class cap_monitor2 extends cap_monitor;
    `uvm_component_utils(cap_monitor2)
    function new(string name, uvm_component parent);
      super.new(name, parent);
    endfunction
  endclass

  // ----------------------------------------------------------- scoreboard
  `uvm_analysis_imp_decl(_exp)
  `uvm_analysis_imp_decl(_act)

  class cap_scoreboard extends uvm_scoreboard;
    `uvm_component_utils(cap_scoreboard)
    uvm_analysis_imp_exp #(cap_item, cap_scoreboard) exp_imp;
    uvm_analysis_imp_act #(cap_item, cap_scoreboard) act_imp;
    bit [7:0] expq[$];
    int n_match = 0;
    int n_mismatch = 0;
    int n_expected = NITEMS;
    function new(string name, uvm_component parent);
      super.new(name, parent);
    endfunction
    function void build_phase(uvm_phase phase);
      super.build_phase(phase);
      exp_imp = new("exp_imp", this);
      act_imp = new("act_imp", this);
    endfunction
    function void write_exp(cap_item t);
      expq.push_back(t.data);
    endfunction
    function void write_act(cap_item t);
      bit [7:0] e;
      if (expq.size() == 0) begin
        n_mismatch++;
        `uvm_error("SB_MISMATCH", $sformatf("unexpected output %02h", t.data))
        return;
      end
      e = expq.pop_front();
      if (e == t.data) n_match++;
      else begin
        n_mismatch++;
        `uvm_error("SB_MISMATCH", $sformatf("expected %02h observed %02h", e, t.data))
      end
    endfunction
    function void check_phase(uvm_phase phase);
      if (n_match + n_mismatch != n_expected)
        `uvm_error("SB_COUNT", $sformatf(
                   "expected %0d outputs, got %0d", n_expected, n_match + n_mismatch))
    endfunction
    function void report_phase(uvm_phase phase);
      $display("CAP_SB match=%0d mismatch=%0d", n_match, n_mismatch);
    endfunction
  endclass

  // ---------------------------------------------------------- agent / env
  class cap_agent extends uvm_agent;
    `uvm_component_utils(cap_agent)
    uvm_sequencer #(cap_item) sqr;
    cap_driver drv;
    cap_monitor mon;
    function new(string name, uvm_component parent);
      super.new(name, parent);
    endfunction
    function void build_phase(uvm_phase phase);
      super.build_phase(phase);
      sqr = uvm_sequencer#(cap_item)::type_id::create("sqr", this);
      drv = cap_driver::type_id::create("drv", this);
      mon = cap_monitor::type_id::create("mon", this);
    endfunction
    function void connect_phase(uvm_phase phase);
      drv.seq_item_port.connect(sqr.seq_item_export);
    endfunction
  endclass

  class cap_env extends uvm_env;
    `uvm_component_utils(cap_env)
    cap_agent agt;
    cap_scoreboard sb;
    function new(string name, uvm_component parent);
      super.new(name, parent);
    endfunction
    function void build_phase(uvm_phase phase);
      super.build_phase(phase);
      agt = cap_agent::type_id::create("agt", this);
      sb  = cap_scoreboard::type_id::create("sb", this);
    endfunction
    function void connect_phase(uvm_phase phase);
      agt.drv.ap.connect(sb.exp_imp);
      agt.mon.ap.connect(sb.act_imp);
    endfunction
  endclass

  // ---------------------------------------------------------------- tests
  class cap_base_test extends uvm_test;
    `uvm_component_utils(cap_base_test)
    cap_env env;
    string phases[$];
    bit raise_objection = 1;
    function new(string name, uvm_component parent);
      super.new(name, parent);
    endfunction
    function void build_phase(uvm_phase phase);
      super.build_phase(phase);
      phases.push_back("build");
      $display("CAP_TEST %s", get_type_name());
      uvm_config_db#(int)::set(this, "env.agt.sqr", "num_items", NITEMS);
      env = cap_env::type_id::create("env", this);
    endfunction
    function void connect_phase(uvm_phase phase);
      phases.push_back("connect");
    endfunction
    function void end_of_elaboration_phase(uvm_phase phase);
      phases.push_back("end_of_elaboration");
    endfunction
    function void start_of_simulation_phase(uvm_phase phase);
      phases.push_back("start_of_simulation");
    endfunction
    task run_phase(uvm_phase phase);
      cap_seq seq;
      int n;
      phases.push_back("run");
      if (!raise_objection) return;
      phase.raise_objection(this);
      seq = cap_seq::type_id::create("seq");
      if (!uvm_config_db#(int)::get(env.agt.sqr, "", "num_items", n))
        `uvm_error("CFG", "num_items not found in config_db")
      seq.num_items = n;
      seq.start(env.agt.sqr);
      #50ns;
      phase.drop_objection(this);
    endtask
    function void extract_phase(uvm_phase phase);
      phases.push_back("extract");
    endfunction
    function void check_phase(uvm_phase phase);
      phases.push_back("check");
    endfunction
    function void report_phase(uvm_phase phase);
      string s;
      phases.push_back("report");
      foreach (phases[i]) s = {s, (i > 0) ? "," : "", phases[i]};
      $display("CAP_PHASES %s", s);
      $display("CAP_TYPES drv=%s mon=%s", env.agt.drv.get_type_name(), env.agt.mon.get_type_name());
    endfunction
    function void final_phase(uvm_phase phase);
      uvm_report_server rs;
      rs = uvm_report_server::get_server();
      $display("CAP_DONE checks=0 fails=%0d", rs.get_severity_count(UVM_ERROR
               ) + rs.get_severity_count(UVM_FATAL));
    endfunction
  endclass

  class cap_pass_test extends cap_base_test;
    `uvm_component_utils(cap_pass_test)
    function new(string name, uvm_component parent);
      super.new(name, parent);
    endfunction
  endclass

  class cap_type_ovr_test extends cap_base_test;
    `uvm_component_utils(cap_type_ovr_test)
    function new(string name, uvm_component parent);
      super.new(name, parent);
    endfunction
    function void build_phase(uvm_phase phase);
      set_type_override_by_type(cap_driver::get_type(), cap_driver2::get_type());
      super.build_phase(phase);
    endfunction
  endclass

  class cap_inst_ovr_test extends cap_base_test;
    `uvm_component_utils(cap_inst_ovr_test)
    string path = "env.agt.mon";
    function new(string name, uvm_component parent);
      super.new(name, parent);
    endfunction
    function void build_phase(uvm_phase phase);
      set_inst_override_by_type(path, cap_monitor::get_type(), cap_monitor2::get_type());
      super.build_phase(phase);
    endfunction
    function void end_of_elaboration_phase(uvm_phase phase);
      cap_monitor2 m2;
      super.end_of_elaboration_phase(phase);
      if (!$cast(m2, env.agt.mon))
        `uvm_error("FACTORY", $sformatf(
                   "instance override missed: mon is %s", env.agt.mon.get_type_name()))
    endfunction
  endclass

  class cap_bad_inst_test extends cap_inst_ovr_test;
    `uvm_component_utils(cap_bad_inst_test)
    function new(string name, uvm_component parent);
      super.new(name, parent);
      path = "env.agnt.mon";  // wrong path: the override must not apply
    endfunction
  endclass

  class cap_bad_drv_test extends cap_base_test;
    `uvm_component_utils(cap_bad_drv_test)
    function new(string name, uvm_component parent);
      super.new(name, parent);
    endfunction
    function void build_phase(uvm_phase phase);
      set_type_override_by_type(cap_driver::get_type(), cap_bad_driver::get_type());
      super.build_phase(phase);
    endfunction
  endclass

  class cap_noobj_test extends cap_base_test;
    `uvm_component_utils(cap_noobj_test)
    function new(string name, uvm_component parent);
      super.new(name, parent);
      raise_objection = 0;
    endfunction
  endclass

  class cap_fatal_test extends cap_base_test;
    `uvm_component_utils(cap_fatal_test)
    function new(string name, uvm_component parent);
      super.new(name, parent);
    endfunction
    task run_phase(uvm_phase phase);
      phase.raise_objection(this);
      #10ns;
      `uvm_fatal("CAP_FATAL", "deliberate fatal")
      phase.drop_objection(this);
    endtask
  endclass
  // Features that depend on the UVM DPI layer, which xsim's precompiled UVM
  // leaves out (UVM_NO_DPI): HDL backdoor access and regular-expression
  // paths in config_db.
  class cap_nodpi_test extends cap_base_test;
    `uvm_component_utils(cap_nodpi_test)
    function new(string name, uvm_component parent);
      super.new(name, parent);
    endfunction
    task run_phase(uvm_phase phase);
      uvm_hdl_data_t val;
      int ok;
      int n;
      phases.push_back("run");
      env.sb.n_expected = 0;
      phase.raise_objection(this);
      #100ns;
      if ($value$plusargs("CAP_HDL=%d", n) && n != 0) begin
        ok = uvm_hdl_read("cap_uvm_top.bus.rst_n", val);
        $display("CAP_HDL_READ ok=%0d val=%0d", ok, val);
      end
      uvm_config_db#(int)::set(null, "/^uvm_test_top\\.env\\.ag.$/", "rx", 5);
      ok = uvm_config_db#(int)::get(env.agt, "", "rx", n);
      $display("CAP_CFG_REGEX found=%0d", ok);
      uvm_config_db#(int)::set(null, "uvm_test_top.env.ag?", "gl", 6);
      ok = uvm_config_db#(int)::get(env.agt, "", "gl", n);
      $display("CAP_CFG_GLOB found=%0d", ok);
      phase.drop_objection(this);
    endtask
  endclass
endpackage
