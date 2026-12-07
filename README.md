# ForxLibs

Official library modules for [Forx](https://github.com/ArturBS-multiuse/Forx) 0.1.00. Each directory is one module. Install them into a project with `frx`:

```bash
frx libs sync          # clones this repository into the Modules Location
cd my-app
frx install math os curl
```

| Module | Purpose | Docs |
|---|---|---|
| `math` | Integer and floating-point math | [math/README.md](math/README.md) |
| `os` | Environment, time, processes, paths | [os/README.md](os/README.md) |
| `curl` | HTTP and HTTPS client over libcurl | [curl/README.md](curl/README.md) |
| `Forja` | Synchronous low-level HTTP engine with strict Hard Modelling | [Forja/README.md](Forja/README.md) |

## Layout of a module

```text
<name>/
  main.fx        Forx interface: extern declarations, called as <name>.function(...)
  native.c       C implementation of each function, named forx_<name>_<function>
  module.json    build metadata: native sources and link libraries
  README.md      reference for users
```

## Requirements

- A C compiler (`cc`) for every module.
- `libcurl` runtime and development link for `curl` (`libcurl4-openssl-dev` on Debian and Ubuntu, `libcurl-devel` on Fedora).

## Contributing a module

1. Create `<name>/` at the top level with the four files above.
2. Declare each function in `main.fx` with `extern func name(...) ReturnType;`. Every extern needs an explicit return type; use `void` for none.
3. Implement `forx_<name>_<function>` in `native.c`. Return integers and booleans as `long long`.
4. Add `README.md` with a function table and an example.
5. Test it: `frx install <name>` in a sample project, then `frx run`.

See [Forx docs: module-system.md](https://github.com/ArturBS-multiuse/Forx/blob/main/docs/module-system.md) for the full extern rules.
