#! /bin/sh
# mkpages.sh -- make docs/index.md (the GitHub Pages site) from README.md: the same page, with links to
# files made absolute and the front matter of the theme.  Run it after changing README.md.
set -e
top=$(cd "$(dirname "$0")/.." && pwd)
{
    printf -- '---\ntitle: snip\ndescription: The PrtSc key takes a screenshot straight into cropping. Enter saves it.\n---\n\n'
    sed -e 's|(COPYING)|(https://github.com/moebiusV/snip/blob/main/COPYING)|g' \
        -e 's|(INSTALL)|(https://github.com/moebiusV/snip/blob/main/INSTALL)|g' \
        -e 's|(HACKING)|(https://github.com/moebiusV/snip/blob/main/HACKING)|g' \
        -e 's|(snip.1)|(https://github.com/moebiusV/snip/blob/main/snip.1)|g' \
        -e 's|(windows/README.txt)|(https://github.com/moebiusV/snip/blob/main/windows/README.txt)|g' \
        "$top/README.md"
} > "$top/docs/index.md"
echo "wrote docs/index.md"
