# Sphinx settings for duality's docs site. docs/docs-site-plan.md; build and preview with
# site/make.py. Pages are Markdown (MyST); reference/ is generated (tools/make_reference.py).

project = "duality"
author = "duality contributors"
copyright = "the duality contributors"

extensions = ["myst_parser"]
source_suffix = {".md": "markdown"}
exclude_patterns = [".venv", "README.md"]

# MyST: ```{directive} fences, ::: fences, and heading anchors so page.md#heading links work.
myst_enable_extensions = ["colon_fence", "deflist"]
myst_heading_anchors = 3

# C++ is the language of every example.
highlight_language = "cpp"
pygments_style = "default"
pygments_dark_style = "monokai"

html_theme = "furo"
html_title = "duality"
html_static_path = ["_static"]
html_css_files = ["site.css", "widgets/kit.css"]
# The widget kit (site/widget-kit.md); deferred so it runs once the page is parsed.
html_js_files = [("widgets/kit.js", {"defer": "defer"})]
html_copy_source = False
html_show_sphinx = False
html_theme_options = {
    # S-4 sets the editor's colours here; until then Furo's own.
    "navigation_with_keys": True,
}
