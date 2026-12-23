#!/bin/sh
# Every strain against the matching rigs, six fights at a time (about 15 s):
#   strain_grid.sh STRAIN_FIGHT [SEEDS]
# STRAIN_FIGHT is the built strain_fight probe. Compare rows: a strain far under the
# others at the same rig is too strong. docs/DESIGN.md ("Broods and Cruisers") has results.
P=${1:?strain_grid.sh STRAIN_FIGHT [SEEDS]}
N=${2:-400}
export P N
{
	i=0
	for s in Swarm Leech Husk Lancer Hex Brood Cruiser Bombarder; do
		echo "Bulwark Mk II v 4, 2 $s, c150|1 4 1 150 $N $i 2"
		echo "Bulwark Mk II v 6, 2 $s, c150|1 6 1 150 $N $i 2"
		echo "Arbiter Mk III v 6 $s, c200|2 6 1 200 $N $i 6"
		echo "Arbiter Mk III v 6 Mk III, 2 $s, c200|2 6 3 200 $N $i 2"
		i=$((i + 1))
	done
	echo "start v 3, c20|0 3 1 20 $N"
	echo "Bulwark Mk II v 6, c100|1 6 1 100 $N"
	echo "Bulwark Mk II v 6, c150|1 6 1 150 $N"
	echo "Arbiter Mk III v 8, c200|2 8 1 200 $N"
	echo "Leviathan Mk IV v 8, c250|3 8 1 250 $N"
	echo "Leviathan Mk IV v 8 Mk IV, c250|3 8 4 250 $N"
} | xargs -P 6 -I{} sh -c 'a="{}"; printf "%-42s %s\n" "${a%%|*}" "$("$P" ${a#*|} | sed -n "s/.*won *\([0-9.]*%\).*\(hull left.*\)/won \1  \2/p")"' | sort
