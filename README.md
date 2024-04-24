# Install

```bash
$ asdf plugin add tree-sitter
$ asdf install tree-sitter latest
$ asdf global tree-sitter latest

$ tree-sitter generate
$ tree-sitter test
```

## Add to Neovim

Add the following:

```lua
local parser_config = require("nvim-treesitter.parsers").get_parser_configs()
parser_config.sdjot = {
    install_info = {
        url = "~/go/src/github.com/corani/tree-sitter-sdjot",
        files = {"src/parser.c", "src/scanner.c"},
        generate_requires_npm = false,
        requires_generate_from_grammar = false,
    },
    filetype = "sdjot",
}

vim.filetype.add({
    extension = {
        sdjot = "sdjot",
    }
})
```

And run:

```
:TSInstall sdjot
```

Symlink the queries:

```bash
$ ln -s ~/go/src/github.com/corani/tree-sitter-sdjot/queries ~/.config/nvim/queries/sdjot
```

After restarting Neovim, you should be able to see the syntax highlighting.
