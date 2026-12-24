#!/bin/zsh
# hold.sh X Y MS PICTURE : touch a sideways page (800 x 480) and take a picture afterwards
cd ${0:A:h:h}
bin/x4 tap $(( $1 * 479.0 / 799 )) $(( $2 * 799.0 / 479 )) $3; sleep ${5:-2.5}; bin/x4 screen real/shots/$4.png
