for x
do
    case "$x" in
        *.png )
            go run ../../tools/reverse/reverse.go < "$x" > "$(dirname "$x")/$(basename "$x" .png).gnp"
            ;;
        *.gnp )
            go run ../../tools/reverse/reverse.go < "$x" > "$(dirname "$x")/$(basename "$x" .gnp).png"
            ;;
        *)
            go run ../../tools/reverse/reverse.go < "$x" > "$x.rev"
            ;;
    esac
done
