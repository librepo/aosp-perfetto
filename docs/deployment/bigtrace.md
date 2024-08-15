# Deploying Bigtrace

### **NOTE: This doc is designed for administrators of Bigtrace services NOT Bigtrace users**

## Summary of Bigtrace

Bigtrace is a tool which facilitates the processing of traces by distributing instances of TraceProcessor across a Kubernetes cluster allowing for processing of traces in O(million)

The design of Bigtrace consists of three main parts:

![](/docs/images/bigtrace/bigtrace-diagram.png)

### Client
There are two clients to interact with Bigtrace - a Python API and Clickhouse
- The Python API exists in the Perfetto python library and can be used similar to the TraceProcessor and BatchTraceProcessor APIs 
- Clickhouse is a data warehousing solution which gives a SQL based interface for the user to write queries which are sent through gRPC to the Orchestrator

### Orchestrator
The Orchestrator is the central component of the service and is responsible for sharding traces to the various Worker pods and streaming the results to the Client.

### Worker
Each Worker runs an instance of TraceProcessor and performs the inputted query on a given trace. Each Worker runs on its own pod in the cluster.


### Superset (optionally)
Superset is the preferred GUI for Clickhouse which offers an SQLLab to run queries in multiple tabs and see the results, as well as providing data vizualisation tools.


## Deploying Bigtrace

### GKE
The recommended way to deploy Bigtrace is on Google Kubernetes Engine and this guide will explain the process

**Prerequisites:**
- A GCP Project
- GCS
- GKE
- gcloud (https://cloud.google.com/sdk/gcloud)
- A clone of the Perfetto directory

---

### Setting up the cluster

#### Creating the cluster
1. Navigate to Kubernetes Engine within GCP
2. Create a Standard cluster (Create > Standard > Configure)
3. Select a location type - Use zonal for best load balancing performance
4. Select a VM type - Preferably standard - e.g. e2-standard-8 or above
5. Enable subsetting for L4 internal load balancers (this is required for services using internal load balancing within the VPC)
6. Create the cluster

#### Accessing the cluster
To use kubectl in order to apply the yaml files for deployments and services you must connect and authenticate with the cluster.

You can follow these instructions on device or in cloud shell using the following command:

```bash
gcloud container clusters get-credentials [CLUSTER_NAME] --zone [ZONE]--project [PROJECT_NAME]
```

---

### Deploying the Orchestrator
The deployment of Orchestrator requires two main steps: Building and pushing the images to Artifact Registry & deploying to the cluster

#### Building and uploading the Orchestrator image
To build the image and push to Artifact Registryfirst navigate to the perfetto directory and then run the following commands:

```bash
docker build -t bigtrace_orchestrator src/bigtrace/orchestrator

docker tag bigtrace_orchestrator [ZONE]-docker.pkg.dev/[PROJECT_NAME]/[REPO_NAME]/bigtrace_orchestrator

docker push [ZONE]-docker.pkg.dev/[PROJECT_NAME]/[REPO_NAME]/bigtrace_orchestrator
```

#### Applying the yaml files
To use the images from the registry which were built in the previous step, the orchestrator-deployment.yaml file must be modified to replace the line

```yaml
image: [ZONE]-docker.pkg.dev/[PROJECT_NAME]/[REPO_NAME]/bigtrace_orchestrator
```

The CPU resources should also be set depending on the vCPUs per pod as chosen before

```yaml
resources:
    requests:
      cpu: [VCPUS_PER_MACHINE]
    limits:
      cpu: [VCPUS_PER_MACHINE]
```

Then to deploy the Orchestrator you apply both the orchestrator-deployment.yaml and the orchestrator-ilb.yaml, for the deployment and internal load balancing service respectively.

```bash
kubectl apply -f orchestrator-deployment.yaml
kubectl apply -f orchestrator-ilb.yaml
```

This deploys the Orchestrator as a single replica in a pod and exposes it as a service for access within the VPC by the client.

### Deploying the Worker
Similar to the Orchestrator first build and push the images to Artifact Registry

```bash
docker build -t bigtrace_worker src/bigtrace/worker

docker tag bigtrace_worker [ZONE]-docker.pkg.dev/[PROJECT_NAME]/[REPO_NAME]/bigtrace_worker

docker push [ZONE]-docker.pkg.dev/[PROJECT_NAME]/[REPO_NAME]/bigtrace_worker
```

Then modify the yaml files to reflect the image as well as fit the required configuration for the use case

```yaml
image: [ZONE]-docker.pkg.dev/[PROJECT_NAME]/[REPO_NAME]/bigtrace_worker
...

replicas: [DESIRED_REPLICA_COUNT]

...

resources:
  requests:
    cpu: [VCPUS_PER_MACHINE]
```

Then deploy the deployment and service as follows:

```bash
kubectl apply -f worker-deployment.yaml
kubectl apply -f worker-service.yaml
```

### Deploying Clickhouse

#### Build and upload the Clickhouse deployment image
This image builds on top of the base Clickhouse image and provides the necessary Python libraries for gRPC to communicate with the Orchestrator
```bash
docker build -t clickhouse src/bigtrace_clickhouse

docker tag clickhouse [ZONE]-docker.pkg.dev/[PROJECT_NAME]/[REPO_NAME]/clickhouse

docker push [ZONE]-docker.pkg.dev/[PROJECT_NAME]/[REPO_NAME]/clickhouse
```

To deploy this on a pod in a cluster, the provided yaml files must be applied using kubectl e.g.

```
kubectl apply -f src/bigtrace_clickhouse/config.yaml

kubectl apply -f src/bigtrace_clickhouse/pvc.yaml

kubectl apply -f src/bigtrace_clickhouse/pv.yaml

kubectl apply -f src/bigtrace_clickhouse/clickhouse-deployment.yaml

kubectl apply -f src/bigtrace_clickhouse/clickhouse-ilb.yaml
```
With the clickhouse-deployment.yaml you must replace the image variable with the URI to the image built in the previous step - which contains the Clickhouse image with the necessary Python files for gRPC installed on top.

#### File summary

### Deployment

Contains the image of the Clickhouse server and configures the necessary volumes and resources

### Internal Load Balancer Service (ILB)

This Internal Load Balancer is used to allow for the Clickhouse server pod to be reached from within the VPC in GKE. This means that VMs outside the cluster are able to access the Clickhouse server through Clickhouse Client, without exposing the service to the public.

### Persistent Volume and Persistent Volume Claim

These files create the necessary volumes for the Clickhouse server to access config files, as well as the user_scripts used for the gRPC executable function to communicate with the Orchestrator.

### Config

This is where Clickhouse config files can be specified to customise the server to the user's requirements (https://clickhouse.com/docs/en/operations/server-configuration-parameters/settings)

#### Accessing Clickhouse through clickhouse-client
After this you should be able to access clickhouse via clickhouse-client

TODO


### Deploying Superset
TODO
https://superset.apache.org/docs/installation/kubernetes