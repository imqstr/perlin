// Gives the Worker the address perlin-reports.pages.dev.
export default {
    fetch: (request, env) => env.REPORTS.fetch(request),
};
