// Capability probe: constrained random (IEEE 1800-2017 clause 18).
//
// Every generated value is checked against its constraint; each feature
// reports one CAP_CHECK line (PASS only if all ITER values satisfied it).
// The run prints CAP_SEED (the -sv_seed it was given, passed again by the
// runner as +CAP_SEED) and CAP_SIG, a signature of the generated stream, so
// the runner can compare runs.
//
// Variants (+CAP_VARIANT=):
//   pass        all constraints active; every check must pass
//   contra      contradictory inline constraint: randomize() must return 0
//   std_contra  std::randomize with a contradictory constraint
//   cmode_off   constraint_mode(0) on lim_c while the check still expects it
//   rmode_on    the check expects a rand_mode(0) variable to stay fixed, but
//               rand_mode is left on
//   dist_mixed  dist weights checked on a variable that also appears in an
//               implication (xsim distorts the weights: a gap)
//   ret_widen   randomize()'s int result passed straight to a longint
//               argument (xsim passes garbage upper bits: a gap)
module rand_probe;
  import cap_pkg::*;
  import rand_pkg::*;

  initial begin
    item it;
    dist_only dk;
    string v;
    int seed_arg;
    int r;
    int unsigned sig;
    int bad_lim, bad_arr, bad_uq, bad_impl, bad_fixed;
    int bad_inline, bad_rc, bad_std, fails;
    int n_kind0, n_dist0, n_flag;
    bit [15:0] rc_seen;
    bit [ 7:0] fixed0;
    bit [ 7:0] sx;
    bit [ 7:0] sy;

    {bad_lim, bad_arr, bad_uq, bad_impl, bad_fixed} = '0;
    {bad_inline, bad_rc, bad_std, fails, n_kind0, n_dist0, n_flag} = '0;
    v = variant();
    if (!$value$plusargs("CAP_SEED=%d", seed_arg)) seed_arg = -1;
    $display("CAP_INFO probe=random variant=%s", v);
    $display("CAP_SEED %0d", seed_arg);
    it  = new();
    dk  = new();
    sig = 32'h811c9dc5;

    if (v == "cmode_off") it.lim_c.constraint_mode(0);
    if (!it.randomize()) fails++;
    fixed0 = it.fixed;
    if (v != "rmode_on") it.fixed.rand_mode(0);

    // randc: calls 0..15 (counting the one above) are one permutation of
    // 0..15, calls 16..31 the next, and so on.
    rc_seen = '0;
    rc_seen[it.rc] = 1;
    for (int n = 1; n <= ITER; n++) begin
      // Inline constraint on top of the class constraints.
      if (!it.randomize() with {payload != 8'd255;}) fails++;
      if (it.lim >= 10) bad_lim++;
      if (!(it.arr.size() inside {[2 : 6]})) bad_arr++;
      foreach (it.arr[i]) begin
        if (!(it.arr[i] inside {[10 : 20]})) bad_arr++;
        if (i > 0 && it.arr[i] <= it.arr[i-1]) bad_arr++;
      end
      for (int i = 0; i < 4; i++)
      for (int j = i + 1; j < 4; j++) if (it.uq[i] == it.uq[j]) bad_uq++;
      if (it.kind == 0) begin
        n_kind0++;
        if (it.payload >= 4) bad_impl++;
      end
      if (it.payload == 8'd255) bad_inline++;
      if (it.flag) begin
        n_flag++;
        if (it.dep != 0) bad_impl++;
      end
      if (it.fixed != fixed0) bad_fixed++;
      if (n % 16 == 0) rc_seen = '0;
      if (rc_seen[it.rc]) bad_rc++;
      rc_seen[it.rc] = 1;
      sig = (sig ^ {it.lim, it.payload, it.dep, it.rc, it.kind, it.flag, 1'b0}) * 32'h01000193;

      if (!dk.randomize()) fails++;
      if (dk.kind == 0) n_dist0++;
    end

    // std::randomize on local variables.
    for (int n = 0; n < 200; n++) begin
      if (!std::randomize(
              sx, sy
          ) with {
            sx < sy;
            sy - sx == 8'd3;
          })
        fails++;
      if (!(sx < sy && sy - sx == 8'd3)) bad_std++;
      sig = (sig ^ {16'h0, sx, sy}) * 32'h01000193;
    end

    check_int("randomize_failures", 0, fails);
    check_int("c_lim_violations", 0, bad_lim);
    check_int("c_arr_size_foreach_violations", 0, bad_arr);
    check_int("pairwise_unique_violations", 0, bad_uq);
    check_int("implication_violations", 0, bad_impl);
    check_int("inline_with_violations", 0, bad_inline);
    check_int("rand_mode_off_changes", 0, bad_fixed);
    check_int("randc_repeats_in_cycle", 0, bad_rc);
    check_int("std_randomize_violations", 0, bad_std);
    check_int("pre_randomize_calls", ITER + 1, it.n_pre);
    check_int("post_randomize_calls", ITER + 1, it.n_post);
    // dist: value 0 has weight 1 of 4 (expected 500 of 2000); the bounds are
    // about 5 standard deviations (sd ~ 19).
    check_bit("dist_only_kind0_share", n_dist0 > 400 && n_dist0 < 600, $sformatf(
              "exp=(400,600) obs=%0d", n_dist0));
    // solve flag before dep: flag is 1 about half the time (sd ~ 22).
    check_bit("solve_before_flag_share", n_flag > 890 && n_flag < 1110, $sformatf(
              "exp=(890,1110) obs=%0d", n_flag));

    if (v == "dist_mixed") begin
      check_bit("dist_mixed_kind0_share", n_kind0 > 400 && n_kind0 < 600, $sformatf(
                "exp=(400,600) obs=%0d", n_kind0));
    end
    // Contradictory constraints must make randomize() return 0.
    if (v == "contra") begin
      r = it.randomize() with {lim > 20;};
      check_int("contra_randomize_ok", 1, r);
    end
    if (v == "std_contra") begin
      r = std::randomize(
          sx
      ) with {
        sx > 8'd200;
        sx < 8'd100;
      };
      check_int("std_contra_randomize_ok", 1, r);
    end
    // Legal randomize() (returns 1) passed straight to check_int's longint
    // argument.
    if (v == "ret_widen") begin
      check_int("randomize_result_as_longint_arg", 1, dk.randomize());
    end

    $display("CAP_SIG %08h", sig);
    done();
    $finish;
  end
endmodule
