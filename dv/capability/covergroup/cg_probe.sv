// Capability probe: covergroups (ADR 0001 decision 5; IEEE 1800-2017 clause 19).
//
// Variants (+CAP_VARIANT=):
//   pass     every bin is hit; every coverage number must be exactly 100.00
//            (or the exact intermediate value checked along the way).
//   hole     one value bin, one cross bin, one clocked bin and one instance
//            bin are left unhit; the checks must fail with the exact lower
//            numbers (80.00, 75.00, 88.75, ...).
//   iff      the sample that would hit bin cp_v.mid has its iff guard false;
//            cp_v must read exactly 80.00.
//   illegal  value 15 (an illegal_bins value) is sampled once; the simulator
//            must report it as an error and must not count it.
module cg_probe;
  import cap_pkg::*;

  // Sampled through sample(): bins, ranges, default, ignore, illegal, iff, cross.
  covergroup cg_fn with function sample (bit [3:0] v, bit en, bit a, bit b);
    option.per_instance = 1;
    cp_v: coverpoint v iff (en) {
      bins zero = {0};
      bins low[] = {[1 : 3]};  // three bins: low[1], low[2], low[3]
      bins mid = {[4 : 7]};
      bins others = default;  // not counted toward coverage (19.5)
      ignore_bins ign = {14};
      illegal_bins bad = {15};
    }
    cp_a: coverpoint a {bins a0 = {0}; bins a1 = {1};}
    cp_b: coverpoint b {bins b0 = {0}; bins b1 = {1};}
    x_ab: cross cp_a, cp_b;  // four cross bins
  endgroup

  // Sampled by a clocking event.
  bit clk = 0;
  bit [1:0] s = 0;
  covergroup cg_clk @(posedge clk);
    option.per_instance = 1;
    cp_s: coverpoint s {bins s[] = {[0 : 3]};}
  endgroup

  // Per-instance versus type coverage (merge_instances = 0: type coverage is
  // the average of the instances, IEEE 1800-2017 table 19-3).
  covergroup cg_inst with function sample (bit [1:0] x);
    option.per_instance = 1;
    type_option.merge_instances = 0;
    cp_x: coverpoint x {bins x[] = {[0 : 3]};}
  endgroup

  cg_fn  fn;
  cg_clk ck;
  cg_inst i1, i2;

  task automatic tick(bit [1:0] val);
    s = val;
    #5 clk = 1;
    #5 clk = 0;
  endtask

  initial begin
    string var_name;
    int covered, total;
    var_name = variant();
    $display("CAP_INFO probe=covergroup variant=%s", var_name);
    fn = new();
    ck = new();
    i1 = new();
    i2 = new();

    // iff: a sample with en=0 must not hit cp_v.zero.
    fn.sample(0, 0, 0, 0);
    check_pct("cp_v_after_iff_false", 0.0, fn.cp_v.get_inst_coverage());
    fn.sample(0, 1, 0, 1);
    check_pct("cp_v_after_zero", 20.0, fn.cp_v.get_inst_coverage());
    // ignore_bins and default bin: not counted, total stays 5.
    fn.sample(14, 1, 1, 0);
    fn.sample(9, 1, 1, 0);
    check_pct("cp_v_after_ignore_default", 20.0, fn.cp_v.get_inst_coverage());
    void'(fn.cp_v.get_inst_coverage(covered, total));
    check_int("cp_v_total_bins", 5, total);
    check_int("cp_v_covered_bins_early", 1, covered);
    fn.sample(1, 1, 0, 0);
    fn.sample(2, 1, 0, 0);
    fn.sample(3, 1, 0, 0);
    check_pct("cp_v_after_low", 80.0, fn.cp_v.get_inst_coverage());
    if (var_name == "illegal") fn.sample(15, 1, 0, 0);
    if (var_name == "iff") fn.sample(5, 0, 0, 0);
    else if (var_name != "hole") fn.sample(5, 1, 0, 0);
    // v=9 lands in the default bin, so this sample only adds the a/b cross.
    if (var_name != "hole") fn.sample(9, 1, 1, 1);
    else fn.sample(9, 1, 1, 0);

    // Clocking-event sampling.
    tick(0);
    tick(1);
    tick(2);
    tick(var_name == "hole" ? 2'd2 : 2'd3);

    // Instances.
    i1.sample(0);
    i1.sample(1);
    i2.sample(0);
    i2.sample(1);
    i2.sample(2);
    if (var_name != "hole") i2.sample(3);

    check_pct("cp_v", 100.0, fn.cp_v.get_inst_coverage());
    check_pct("cp_a", 100.0, fn.cp_a.get_inst_coverage());
    check_pct("cp_b", 100.0, fn.cp_b.get_inst_coverage());
    check_pct("x_ab", 100.0, fn.x_ab.get_inst_coverage());
    void'(fn.x_ab.get_inst_coverage(covered, total));
    check_int("x_ab_total_bins", 4, total);
    check_pct("cg_fn_inst", 100.0, fn.get_inst_coverage());
    check_pct("cg_fn_type", 100.0, fn.get_coverage());
    check_pct("cg_clk_inst", 100.0, ck.get_inst_coverage());
    check_pct("cg_inst_i1", 50.0, i1.get_inst_coverage());
    check_pct("cg_inst_i2", 100.0, i2.get_inst_coverage());
    check_pct("cg_inst_type", 75.0, cg_inst::get_coverage());
    done();
    $finish;
  end
endmodule
