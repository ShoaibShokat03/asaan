// Writes a log of 800,000 lines, reads it back, finds the errors and one address, and says which services had the most errors.
package main

import (
	"fmt"
	"os"
	"sort"
	"strconv"
	"strings"
)

func need(err error) {
	if err != nil {
		panic(err)
	}
}

func writeLog() {
	var text []byte
	x := 42
	for i := 1; i <= 800000; i++ {
		x = (x*1103515245 + 12345) % 2147483648
		r := x >> 8
		if i > 1 {
			text = append(text, '\n')
		}
		text = strconv.AppendInt(text, int64(i), 10)
		if r%100 < 3 {
			text = append(text, " ERROR service"...)
		} else if r%100 < 10 {
			text = append(text, " WARN service"...)
		} else {
			text = append(text, " INFO service"...)
		}
		text = strconv.AppendInt(text, int64((r>>3)%20), 10)
		text = append(text, " GET /items/"...)
		text = strconv.AppendInt(text, int64(r%5000), 10)
		text = append(text, " took "...)
		text = strconv.AppendInt(text, int64((r>>5)%900), 10)
		text = append(text, " ms"...)
	}
	need(os.WriteFile("fair-data.txt", text, 0o644))
}

type service struct {
	name  string
	count int
}

func main() {
	writeLog()
	data, err := os.ReadFile("fair-data.txt")
	need(err)
	lines, found, errors, time := 0, 0, 0, 0
	counts := map[string]int{}
	for _, line := range strings.Split(string(data), "\n") {
		lines++
		if strings.Contains(line, "/items/777 ") {
			found++
		}
		if strings.Contains(line, " ERROR ") {
			parts := strings.Split(line, " ")
			errors++
			n, err := strconv.Atoi(parts[6])
			need(err)
			time += n
			counts[parts[2]]++
		}
	}
	var services []service
	for name, count := range counts {
		services = append(services, service{name, count})
	}
	sort.Slice(services, func(i, j int) bool {
		if services[i].count != services[j].count {
			return services[i].count > services[j].count
		}
		return services[i].name < services[j].name
	})
	fmt.Print(lines, " ", found, " ", errors, " ", time)
	for _, s := range services[:3] {
		fmt.Printf(" %s:%d", s.name, s.count)
	}
	fmt.Println()
}
