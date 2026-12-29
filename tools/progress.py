"""Shows how far the slow steps are."""


def map_with_progress(executor, title, function, first_values, *more_values):
    """Like executor.map, but returns a list and counts the finished parts on the screen."""
    total = len(first_values)
    results = []
    for result in executor.map(function, first_values, *more_values):
        results.append(result)
        print(f"\r  {title}: {len(results)} of {total}", end="", flush=True)
    print()
    return results
