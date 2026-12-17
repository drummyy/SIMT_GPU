// Capability probe: immediate and deferred assertions, $error, $fatal,
// $warning, $stop, and how each shows up in the log and exit status
// (IEEE 1800-2017 16.3, 16.4, 20.10).
//
// Variants (+CAP_VARIANT=):
//   pass       every assertion holds; one $warning and one $info are printed
//   error3     three $error calls; simulation continues to the end
//   fatal      $fatal(1) stops the simulation before CAP_DONE
//   noelse     failing assert without an else branch (default message)
//   else       failing assert with an else $error branch
//   deferred   a deferred assertion (assert #0 / assert final) whose
//              condition stays false; a zero-width glitch in pass must not
//              fire them
//   stop       $stop in batch mode
//   hang       never calls $finish: the runner's timeout must catch it
module imm_probe;
  import cap_pkg::*;

  logic x = 1;
  logic y = 1;
  int n_imm_fail = 0;
  string v;

  // Deferred assertions in an always_comb: a 0 -> 1 glitch inside one time
  // step must not report (16.4); a final 0 must report exactly once.
  always_comb begin
    a_def0 :
    assert #0 (x)
    else $error("IMM_FAIL a_def0");
    a_deffinal :
    assert final (y)
    else $error("IMM_FAIL a_deffinal");
  end

  initial begin
    v = variant();
    $display("CAP_INFO probe=immediate variant=%s", v);
    #1;

    a_true :
    assert (v.len() > 0)
    else $error("IMM_FAIL a_true");

    $warning("IMM_WARNING expected");
    $info("IMM_INFO expected");

    // Zero-width glitch: x and y go 0 then 1 in the same time step.
    x = 0;
    y = 0;
    x = 1;
    y = 1;
    #1;

    case (v)
      "error3": begin
        $error("IMM_ERROR one");
        $error("IMM_ERROR two");
        $error("IMM_ERROR three");
      end
      "fatal": $fatal(1, "IMM_FATAL stop here");
      "noelse": begin
        a_noelse : assert (v == "never");
      end
      "else": begin
        a_else :
        assert (v == "never")
        else begin
          n_imm_fail++;
          $error("IMM_FAIL a_else");
        end
      end
      "deferred": begin
        x = 0;
        y = 0;
        #1;
        x = 1;
        y = 1;
      end
      "stop":  $stop;
      "hang":  forever #10;
      default: ;
    endcase
    #1;
    check_int("n_imm_fail", v == "else" ? 1 : 0, n_imm_fail);
    done();
    $finish;
  end
endmodule
