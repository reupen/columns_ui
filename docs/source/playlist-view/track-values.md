# Track values

Track values, previously called global variables, are named values that are
defined in the track values script. Defined values can be accessed in display,
style and sorting scripts.

To use track values in display and style scripts, the ‘Use track values in
display and style scripts’ option on the Track values tab on the Playlist view
preferences page must be enabled.

To use track values when sorting by a column, the ‘Use track values when sorting
by a column’ option must be enabled.

The track values script is executed once per track; it does not let you persist
or share values across different tracks.

## Track values script

This script is where track values are defined. It can be edited from the Track
values tab on the Playlist view preferences page.

### Setting variables

You can set values using the `$set_global()` function. The syntax is as follows:

```
$set_global(<name>,<value>)
```

```{note}
You cannot access any defined track values within the global
script itself.
```

```{note}
You cannot call `$set_global()` with the same name more than once. Use `$puts()` and `$get()` if you need to store values temporarily within the script.
```

## Accessing track values

You can access track values in your display and style scripts using the
`$get_global()` function.

The syntax for using `$get_global()` is as follows:

```
$get_global(<variable name>)
```

`$get_global()` can also be used in boolean contexts such as with `$if()` (where
it will evaluate to true if a value with that name exists).
