// 400,000 lines of 10 words: looks for "w77 " in each line, then splits the line and looks at each word.
package main

import (
	"fmt"
	"strconv"
	"strings"
)

func main() {
	var b strings.Builder
	x := 42
	for i := 0; i < 4000000; i++ {
		x = (x*1103515245 + 12345) % 2147483648
		if i > 0 && i%10 == 0 {
			b.WriteByte('\n')
		} else if i > 0 {
			b.WriteByte(' ')
		}
		b.WriteByte('w')
		b.WriteString(strconv.Itoa((x >> 16) % 1000))
	}
	text := b.String()
	lines, hits, places, words, letters, starts := 0, 0, 0, 0, 0, 0
	for _, line := range strings.Split(text, "\n") {
		lines++
		if at := strings.Index(line, "w77 "); at >= 0 {
			hits++
			places += at
		}
		for _, word := range strings.Split(line, " ") {
			words++
			letters += len(word)
			if strings.HasPrefix(word, "w1") {
				starts++
			}
		}
	}
	fmt.Println(len(text), lines, hits, places, words, letters, starts)
}
