// SolidCraft on FlowRV. The input file is compiled into the ELF (the
// `xxd -i` way: FlowRV has no files, `read` returns EOF), named by the
// SC_INPUT environment variable at build time. Output goes to stdout, which
// FlowRV captures.
//
// Input: one JSON object with a "method":
//   {"method":"commands"}                 -> the command ids, one a line
//   {"method":"script","script":{...}}    -> run a SolidCraft script and print
//                                            every body as OBJ (`o <name>`)
//   {"method":"inspect","script":{...}}   -> per body: name, vertices,
//                                            triangles, bounds (JSON)
// No Rust start-up: std's runtime init polls fds 0-2 with ppoll, which FlowRV's
// bridge refuses (ENOSYS), and std aborts on that. A C main skips it.
#![no_main]

use serde_json::{Value, json};
use solidcraft_engine::{Session, command_specs};
use std::io::Write;

static INPUT: &[u8] = include_bytes!(env!("SC_INPUT"));

fn run(input: &Value, out: &mut String) -> Result<(), String> {
    let method = input["method"].as_str().unwrap_or("script");
    if method == "commands" {
        for spec in command_specs() {
            out.push_str(&format!("{}\n", spec.id));
        }
        return Ok(());
    }
    let mut session = Session::default();
    session.run_script(&input["script"]).map_err(|e| e.to_string())?;
    let world = session.world_state().map_err(|e| e.to_string())?;
    let mut base = 1usize;
    let mut report = Vec::new();
    for mb in world.bodies.iter() {
        let mesh = mb.mesh();
        if method == "inspect" {
            let (mut lo, mut hi) = ([f64::INFINITY; 3], [f64::NEG_INFINITY; 3]);
            for p in &mesh.positions {
                for (k, v) in [p.x, p.y, p.z].into_iter().enumerate() {
                    lo[k] = lo[k].min(v);
                    hi[k] = hi[k].max(v);
                }
            }
            report.push(json!({"name": mb.name, "vertices": mesh.positions.len(),
                "triangles": mesh.triangles.len(),
                "min": lo, "max": hi}));
            continue;
        }
        out.push_str(&format!("o {}\n", mb.name));
        for p in &mesh.positions {
            out.push_str(&format!("v {} {} {}\n", p.x, p.y, p.z));
        }
        for n in &mesh.normals {
            out.push_str(&format!("vn {} {} {}\n", n.x, n.y, n.z));
        }
        for t in &mesh.triangles {
            let [a, b, c] = [t[0] as usize + base, t[1] as usize + base, t[2] as usize + base];
            out.push_str(&format!("f {a}//{a} {b}//{b} {c}//{c}\n"));
        }
        base += mesh.positions.len();
    }
    if method == "inspect" {
        out.push_str(&serde_json::to_string_pretty(&report).unwrap());
        out.push('\n');
    }
    Ok(())
}

#[unsafe(no_mangle)]
extern "C" fn main(_argc: i32, _argv: *const *const u8) -> i32 {
    // The engine's command families (solidcraft-engine-app's install() adds CAM, not needed here).
    solidcraft_engine::cmd::install(&[]);
    let mut out = String::new();
    let code = match serde_json::from_slice::<Value>(INPUT) {
        Err(e) => {
            out.push_str(&format!("# input is not JSON: {e}\n"));
            2
        }
        Ok(input) => match run(&input, &mut out) {
            Ok(()) => 0,
            Err(e) => {
                out.push_str(&format!("# failed: {e}\n"));
                1
            }
        },
    };
    let mut stdout = std::io::stdout();
    let _ = stdout.write_all(out.as_bytes());
    let _ = stdout.flush();
    code
}
