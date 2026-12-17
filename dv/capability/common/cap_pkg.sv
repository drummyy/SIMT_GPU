// Capability-suite reporting helpers (ADR 0001 decision 5).
//
// Every probe reports each self-check as one line:
//   CAP_CHECK PASS <name> exp=<expected> obs=<observed>
//   CAP_CHECK FAIL <name> exp=<expected> obs=<observed>
// and ends with:
//   CAP_DONE checks=<n> fails=<m>
// dv/capability/run.sh counts these lines. xsim exits 0 even after $error or
// $fatal, so the runner never trusts the exit status alone.
package cap_pkg;

  int unsigned n_checks = 0;
  int unsigned n_fails = 0;

  function automatic void check_int(string name, longint expected, longint observed);
    n_checks++;
    if (expected == observed) begin
      $display("CAP_CHECK PASS %s exp=%0d obs=%0d", name, expected, observed);
    end else begin
      n_fails++;
      $display("CAP_CHECK FAIL %s exp=%0d obs=%0d", name, expected, observed);
    end
  endfunction

  // Coverage percentages are compared at two decimals, the precision the
  // runner also uses for xcrg report numbers.
  function automatic void check_pct(string name, real expected, real observed);
    string e;
    string o;
    e = $sformatf("%0.2f", expected);
    o = $sformatf("%0.2f", observed);
    n_checks++;
    if (e == o) begin
      $display("CAP_CHECK PASS %s exp=%s obs=%s", name, e, o);
    end else begin
      n_fails++;
      $display("CAP_CHECK FAIL %s exp=%s obs=%s", name, e, o);
    end
  endfunction

  function automatic void check_str(string name, string expected, string observed);
    n_checks++;
    if (expected == observed) begin
      $display("CAP_CHECK PASS %s exp=%s obs=%s", name, expected, observed);
    end else begin
      n_fails++;
      $display("CAP_CHECK FAIL %s exp=%s obs=%s", name, expected, observed);
    end
  endfunction

  function automatic void check_bit(string name, bit ok, string detail = "");
    n_checks++;
    if (ok) begin
      $display("CAP_CHECK PASS %s %s", name, detail);
    end else begin
      n_fails++;
      $display("CAP_CHECK FAIL %s %s", name, detail);
    end
  endfunction

  function automatic void done();
    $display("CAP_DONE checks=%0d fails=%0d", n_checks, n_fails);
  endfunction

  function automatic string variant();
    string v;
    if (!$value$plusargs("CAP_VARIANT=%s", v)) v = "pass";
    return v;
  endfunction

endpackage
